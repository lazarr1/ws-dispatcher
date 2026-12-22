#include "wsdispatcher/session.hpp"

#include <boost/asio/buffer.hpp>
#include <boost/asio/dispatch.hpp>
#include <boost/asio/post.hpp>

#include <chrono>
#include <exception>
#include <iostream>
#include <iterator>
#include <utility>

Session::Session(tcp::socket& socket, net::thread_pool &tp, net::io_context&, std::unique_ptr<IServiceHandler> sh)
 : ws_(std::move(socket)), workers_(tp), sh_(std::move(sh))
{

}

void Session::start(){
    net::dispatch(ws_.get_executor(), [self = shared_from_this()] {
        // Drop clients that never finish the opening or closing handshake.
        websocket::stream_base::timeout timeout{};
        timeout.handshake_timeout = std::chrono::seconds(30);
        timeout.idle_timeout = websocket::stream_base::none();
        timeout.keep_alive_pings = false;
        self->ws_.set_option(timeout);

        // Consecutive small replies would otherwise wait on the client's delayed ACKs (~40ms).
        beast::error_code ignored;
        self->ws_.next_layer().set_option(tcp::no_delay(true), ignored);

        // Reads the upgrade request itself, so frames sent right behind it stay in the stream,
        // and requests that are not valid upgrades are answered with an HTTP error.
        self->ws_.async_accept([self](beast::error_code ec) {
            if (ec) {
                std::cerr << "Accept error: " << ec.message() << std::endl;
                return;
            }

            self->do_read();
        });
    });
}

void Session::do_read() {
    ws_.async_read(buffer_,
        [self = shared_from_this()](beast::error_code ec, std::size_t) {
            if (ec) {
                if (ec != websocket::error::closed && ec != net::error::operation_aborted) {
                    std::cerr << "Read error: " << ec.message() << std::endl;
                }
                return;
            }

            std::string message = beast::buffers_to_string(self->buffer_.data());
            self->buffer_.consume(self->buffer_.size());

            // Offload message processing to the worker pool. The next read only starts once
            // the result is back, so a handler never runs concurrently with itself.
            net::post(self->workers_, [self, message = std::move(message)]() mutable {
                self->process(std::move(message));
            });
        }
    );
}

// Runs on a worker thread.
void Session::process(std::string message) {
    ServiceResult result;
    try {
        result = sh_->onMessage(std::move(message));
    } catch (const std::exception& e) {
        std::cerr << "Service handler threw: " << e.what() << std::endl;
        result.action = SessionAction::Error;
    } catch (...) {
        std::cerr << "Service handler threw an unknown exception" << std::endl;
        result.action = SessionAction::Error;
    }

    net::post(ws_.get_executor(), [self = shared_from_this(), result = std::move(result)]() mutable {
        self->handle_result(std::move(result));
    });
}

void Session::handle_result(ServiceResult result) {
    if (writeFailed_) {
        return;
    }

    messageQueue_.insert(messageQueue_.end(),
        std::make_move_iterator(result.outgoing_msgs.begin()),
        std::make_move_iterator(result.outgoing_msgs.end()));

    if (result.action == SessionAction::Continue) {
        do_read();
    } else {
        pendingClose_ = result.action == SessionAction::Error
            ? websocket::close_code::internal_error
            : websocket::close_code::normal;
    }

    do_write();
}

void Session::do_write() {
    if (writeInProgress_ || writeFailed_) {
        return;
    }

    if (messageQueue_.empty()) {
        if (pendingClose_) {
            do_close(*std::exchange(pendingClose_, std::nullopt));
        }
        return;
    }

    writeInProgress_ = true;

    ws_.async_write(net::buffer(messageQueue_.front()),
    [self = shared_from_this()](beast::error_code ec, std::size_t) {
        self->writeInProgress_ = false;

        if (ec) {
            std::cerr << "Write failed: " << ec.message() << std::endl;
            // The connection is unusable. Closing the socket also ends any pending read.
            self->writeFailed_ = true;
            self->messageQueue_.clear();
            beast::error_code ignored;
            self->ws_.next_layer().close(ignored);
            return;
        }

        self->messageQueue_.pop_front();
        self->do_write();
    });
}

void Session::do_close(websocket::close_code code) {
    ws_.async_close(code, [self = shared_from_this()](beast::error_code ec) {
        if (ec && ec != net::error::operation_aborted) {
            std::cerr << "Close error: " << ec.message() << std::endl;
        }
    });
}
