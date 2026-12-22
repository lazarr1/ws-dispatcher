#pragma once

#include <deque>
#include <memory>
#include <optional>
#include <string>

#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/websocket.hpp>

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/thread_pool.hpp>

#include "service_handler.hpp"

namespace beast = boost::beast;             // from <boost/beast.hpp>
namespace http = beast::http;               // from <boost/beast/http.hpp>
namespace websocket = beast::websocket;     // from <boost/beast/websocket.hpp>

namespace net = boost::asio;
using tcp = boost::asio::ip::tcp;

// One WebSocket connection. All members except sh_ are only touched from the socket's
// executor; sh_ is only used by the single worker task that is in flight between reads.
class Session: public std::enable_shared_from_this<Session>{
public:
    Session(tcp::socket& socket, net::thread_pool &tp, net::io_context& ioc, std::unique_ptr<IServiceHandler> sh);

    void start();
    void do_read();

    void do_write();


private:
    void process(std::string message);
    void handle_result(ServiceResult result);
    void do_close(websocket::close_code code);

    websocket::stream<tcp::socket> ws_;
    net::thread_pool& workers_;
    std::unique_ptr<IServiceHandler> sh_;

    beast::flat_buffer buffer_;
    std::deque<std::string> messageQueue_;

    bool writeInProgress_ = false;
    bool writeFailed_ = false;
    // Set once the handler asks to close; the close is sent after the queue drains.
    std::optional<websocket::close_code> pendingClose_;
};
