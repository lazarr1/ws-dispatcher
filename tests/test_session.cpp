// End-to-end tests: a real Dispatcher on a loopback port, driven by a Beast client.
#include <gtest/gtest.h>

#include "wsdispatcher/dispatcher.hpp"
#include "wsdispatcher/service_handler.hpp"

#include <boost/asio/read_until.hpp>
#include <boost/asio/write.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

std::atomic<int> liveHandlers{0};
std::mutex framesMutex;
std::vector<std::uintptr_t> acceptFrames;

class ScriptedHandler : public IServiceHandler {
public:
    ScriptedHandler() {
        ++liveHandlers;
#if defined(__GNUC__) || defined(__clang__)
        // Handlers are constructed on the I/O thread, so this records how deep its stack is.
        std::lock_guard lock(framesMutex);
        acceptFrames.push_back(reinterpret_cast<std::uintptr_t>(__builtin_frame_address(0)));
#endif
    }
    ~ScriptedHandler() override { --liveHandlers; }

    ServiceResult onMessage(std::string msg) override {
        ServiceResult r;
        if (msg == "silent") {
            return r;
        }
        if (msg == "throw") {
            throw std::runtime_error("handler failure");
        }
        if (msg == "flood") {
            r.outgoing_msgs.assign(32, std::string(1024 * 1024, 'x'));
            return r;
        }
        if (msg == "close" || msg == "error") {
            for (int i = 0; i < 20; ++i) {
                r.outgoing_msgs.push_back("bye " + std::to_string(i));
            }
            r.action = msg == "close" ? SessionAction::Close : SessionAction::Error;
            return r;
        }
        r.outgoing_msgs = {msg + " 1", msg + " 2", msg + " 3"};
        return r;
    }
};

using Client = websocket::stream<tcp::socket>;

class SessionTest : public ::testing::Test {
protected:
    void SetUp() override {
        {
            std::lock_guard lock(framesMutex);
            acceptFrames.clear();
        }
        // Another process may grab the probed port before we bind it, so try a few times.
        for (int attempt = 0; !dispatcher_; ++attempt) {
            endpoint_ = freeEndpoint();
            try {
                dispatcher_ = std::make_shared<Dispatcher<ScriptedHandler>>(workers_, ioc_, endpoint_);
            } catch (const boost::system::system_error&) {
                if (attempt == 10) throw;
            }
        }
        server_ = std::thread([this] { dispatcher_->do_accept(); });
    }

    void TearDown() override {
        ioc_.stop();
        server_.join();
        workers_.join();
    }

    tcp::endpoint freeEndpoint() {
        tcp::acceptor probe(clientIoc_, tcp::endpoint(net::ip::address_v4::loopback(), 0));
        return probe.local_endpoint();
    }

    tcp::socket connectTcp() {
        tcp::socket s(clientIoc_);
        s.connect(endpoint_);
        return s;
    }

    Client connect() {
        Client ws(connectTcp());
        ws.handshake("localhost", "/");
        return ws;
    }

    static std::string read(Client& ws) {
        beast::flat_buffer buf;
        ws.read(buf);
        return beast::buffers_to_string(buf.data());
    }

    static void expectReplies(Client& ws, const std::string& msg) {
        ws.write(net::buffer(msg));
        EXPECT_EQ(read(ws), msg + " 1");
        EXPECT_EQ(read(ws), msg + " 2");
        EXPECT_EQ(read(ws), msg + " 3");
    }

    static bool waitForNoHandlers() {
        for (int i = 0; i < 500 && liveHandlers != 0; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return liveHandlers == 0;
    }

    static void expectClosed(Client& ws, websocket::close_code code) {
        beast::flat_buffer buf;
        beast::error_code ec;
        ws.read(buf, ec);
        EXPECT_EQ(ec, websocket::error::closed) << ec.message();
        EXPECT_EQ(ws.reason().code, code);
    }

    net::io_context clientIoc_;
    net::io_context ioc_;
    net::thread_pool workers_{4};
    tcp::endpoint endpoint_;
    std::shared_ptr<Dispatcher<ScriptedHandler>> dispatcher_;
    std::thread server_;
};

TEST_F(SessionTest, RepliesArriveInOrder) {
    auto ws = connect();
    for (int i = 0; i < 50; ++i) {
        expectReplies(ws, "m" + std::to_string(i));
    }
}

TEST_F(SessionTest, MessagesWithoutRepliesAreAccepted) {
    auto ws = connect();
    ws.write(net::buffer(std::string("silent")));
    ws.write(net::buffer(std::string("silent")));
    expectReplies(ws, "after");
}

TEST_F(SessionTest, CloseDeliversQueuedRepliesFirst) {
    auto ws = connect();
    ws.write(net::buffer(std::string("close")));
    for (int i = 0; i < 20; ++i) {
        ASSERT_EQ(read(ws), "bye " + std::to_string(i));
    }
    expectClosed(ws, websocket::close_code::normal);
}

TEST_F(SessionTest, ErrorClosesWithInternalError) {
    auto ws = connect();
    ws.write(net::buffer(std::string("error")));
    for (int i = 0; i < 20; ++i) {
        ASSERT_EQ(read(ws), "bye " + std::to_string(i));
    }
    expectClosed(ws, websocket::close_code::internal_error);
}

TEST_F(SessionTest, ThrowingHandlerOnlyClosesItsOwnSession) {
    auto other = connect();
    auto ws = connect();
    ws.write(net::buffer(std::string("throw")));
    expectClosed(ws, websocket::close_code::internal_error);
    expectReplies(other, "still here");
}

TEST_F(SessionTest, PlainHttpRequestGetsAnErrorResponse) {
    auto s = connectTcp();
    net::write(s, net::buffer(std::string("GET / HTTP/1.1\r\nHost: localhost\r\n\r\n")));
    beast::flat_buffer buf;
    http::response<http::string_body> res;
    beast::error_code ec;
    http::read(s, buf, res, ec);
    ASSERT_FALSE(ec) << ec.message();
    EXPECT_EQ(http::to_status_class(res.result()), http::status_class::client_error);

    auto ws = connect();
    expectReplies(ws, "ok");
}

TEST_F(SessionTest, FrameSentTogetherWithHandshakeIsNotCorrupted) {
    auto s = connectTcp();
    std::string bytes =
        "GET / HTTP/1.1\r\nHost: localhost\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
        "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n";
    bytes += std::string("\x81\x82\x00\x00\x00\x00hi", 8);  // masked text frame "hi", zero mask
    net::write(s, net::buffer(bytes));

    std::string in;
    net::read_until(s, net::dynamic_buffer(in), "hi 3");
    EXPECT_NE(in.find("hi 1"), std::string::npos);
}

TEST_F(SessionTest, SessionIsReleasedWhenClientVanishesMidWrite) {
    {
        auto ws = connect();
        ws.write(net::buffer(std::string("flood")));
        beast::flat_buffer buf;
        ws.read(buf);
        ws.next_layer().set_option(net::socket_base::linger(true, 0));
        ws.next_layer().close();
    }
    EXPECT_TRUE(waitForNoHandlers()) << "session leaked after a failed write";
    auto ws = connect();
    expectReplies(ws, "ok");
}

TEST_F(SessionTest, StackDoesNotGrowPerConnection) {
    for (int i = 0; i < 50; ++i) {
        auto ws = connect();
        expectReplies(ws, "x");
    }
    std::lock_guard lock(framesMutex);
    if (acceptFrames.empty()) {
        GTEST_SKIP() << "no frame address on this compiler";
    }
    auto [lo, hi] = std::minmax_element(acceptFrames.begin(), acceptFrames.end());
    EXPECT_LT(*hi - *lo, 4096u);
}

TEST_F(SessionTest, ConcurrentClients) {
    std::vector<std::thread> clients;
    for (int c = 0; c < 8; ++c) {
        clients.emplace_back([this, c] {
            net::io_context ioc;
            Client ws{tcp::socket(ioc)};
            ws.next_layer().connect(endpoint_);
            ws.handshake("localhost", "/");
            for (int i = 0; i < 25; ++i) {
                expectReplies(ws, std::to_string(c) + ":" + std::to_string(i));
            }
        });
    }
    for (auto& t : clients) {
        t.join();
    }
}

}  // namespace
