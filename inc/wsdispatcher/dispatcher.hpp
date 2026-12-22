#pragma once

#include "service_handler.hpp"
#include "session.hpp"

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/strand.hpp>
#include <boost/asio/thread_pool.hpp>

#include <chrono>
#include <concepts>
#include <exception>
#include <iostream>
#include <memory>

namespace net = boost::asio;
using tcp = boost::asio::ip::tcp;

template <typename T>
concept ServiceHandler =
    std::derived_from<T, IServiceHandler>;

template <ServiceHandler T>
class Dispatcher: public std::enable_shared_from_this<Dispatcher<T>>{
public:

    Dispatcher(net::thread_pool &tp, net::io_context& ioc, const tcp::endpoint& endpoint)
    : socket_(net::make_strand(ioc)), acceptor_(ioc, endpoint), retryTimer_(ioc), tp_(tp), ioc_(ioc)
    {
    }

    // Starts accepting connections and runs the io_context. Blocks until it is stopped.
    void do_accept(){
        accept_next();
        ioc_.run();
    }

private:

    void accept_next(){
        auto weakSelf = this->weak_from_this();

        acceptor_.async_accept(socket_,
            [weakSelf](const boost::system::error_code& error) {
                auto self = weakSelf.lock();
                if (!self || error == net::error::operation_aborted) {
                    return;
                }

                if (error) {
                    std::cerr << "Failed to accept at dispatcher level, with error: " << error << std::endl;
                    // Errors such as running out of file descriptors persist, so don't spin on them.
                    self->retry_later();
                    return;
                }

                self->start_session();
                self->accept_next();
            }
        );
    }

    void start_session(){
        try {
            std::make_shared<Session>(socket_, tp_, ioc_, std::make_unique<T>())->start();
        } catch (const std::exception& e) {
            std::cerr << "Failed to start session: " << e.what() << std::endl;
        }
        // Each session gets its own strand, so the io_context may be run by several threads.
        socket_ = tcp::socket(net::make_strand(ioc_));
    }

    void retry_later(){
        auto weakSelf = this->weak_from_this();

        retryTimer_.expires_after(std::chrono::milliseconds(100));
        retryTimer_.async_wait([weakSelf](const boost::system::error_code& error) {
            auto self = weakSelf.lock();
            if (self && !error) {
                self->accept_next();
            }
        });
    }

    tcp::socket socket_;
    tcp::acceptor acceptor_;
    net::steady_timer retryTimer_;

    net::thread_pool& tp_;
    net::io_context& ioc_;
};
