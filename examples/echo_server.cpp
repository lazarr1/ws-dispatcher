#include "wsdispatcher/dispatcher.hpp"
#include "wsdispatcher/service_handler.hpp"

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/thread_pool.hpp>

#include <cstdlib>
#include <exception>
#include <iostream>
#include <memory>

int main() {
    try {
        net::io_context ioc;
        net::thread_pool workers(5);
        tcp::endpoint endpoint(tcp::v4(), 8080);

        auto dispatcher = std::make_shared<Dispatcher<ExampleServiceHandler>>(workers, ioc, endpoint);
        std::cout << "Listening on port " << endpoint.port() << std::endl;
        dispatcher->do_accept();
    } catch (const std::exception& e) {
        std::cerr << "Fatal: " << e.what() << std::endl;
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
