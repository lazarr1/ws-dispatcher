#include <gtest/gtest.h>
#include "wsdispatcher/service_handler.hpp"
#include "wsdispatcher/dispatcher.hpp"

// ============================================================================
// ServiceHandler Tests
// ============================================================================

class ServiceHandlerTest : public ::testing::Test {
protected:
    ExampleServiceHandler handler_;
};

// Test that ExampleServiceHandler can be instantiated
TEST_F(ServiceHandlerTest, CanInstantiate) {
    EXPECT_EQ(handler_.exampleState, 0);
}

// Test first message processing
TEST_F(ServiceHandlerTest, FirstMessageProcessing) {
    ServiceResult result = handler_.onMessage("test message 1");
    
    EXPECT_EQ(handler_.exampleState, 1);
    EXPECT_EQ(result.outgoing_msgs.size(), 1);
    EXPECT_EQ(result.outgoing_msgs[0], "packet 1");
    EXPECT_EQ(result.action, SessionAction::Continue);
}

// Test second message processing
TEST_F(ServiceHandlerTest, SecondMessageProcessing) {
    handler_.onMessage("test message 1");
    ServiceResult result = handler_.onMessage("test message 2");
    
    EXPECT_EQ(handler_.exampleState, 2);
    EXPECT_EQ(result.outgoing_msgs.size(), 1);
    EXPECT_EQ(result.outgoing_msgs[0], "packet 2");
    EXPECT_EQ(result.action, SessionAction::Continue);
}

// Test third message and state reset
TEST_F(ServiceHandlerTest, ThirdMessageAndStateReset) {
    handler_.onMessage("test message 1");
    handler_.onMessage("test message 2");
    ServiceResult result = handler_.onMessage("test message 3");
    
    EXPECT_EQ(handler_.exampleState, 0);
    EXPECT_EQ(result.outgoing_msgs.size(), 1);
    EXPECT_EQ(result.outgoing_msgs[0], "Finished processing");
    EXPECT_EQ(result.action, SessionAction::Continue);
}

// Test cycling through states multiple times
TEST_F(ServiceHandlerTest, CycleMultipleTimes) {
    for (int cycle = 0; cycle < 3; ++cycle) {
        handler_.onMessage("message 1");
        EXPECT_EQ(handler_.exampleState, 1);
        
        handler_.onMessage("message 2");
        EXPECT_EQ(handler_.exampleState, 2);
        
        ServiceResult result = handler_.onMessage("message 3");
        EXPECT_EQ(handler_.exampleState, 0);
        EXPECT_EQ(result.outgoing_msgs[0], "Finished processing");
    }
}

// ============================================================================
// ServiceResult Tests
// ============================================================================

TEST(ServiceResultTest, DefaultConstruction) {
    ServiceResult result;
    EXPECT_EQ(result.action, SessionAction::Continue);
    EXPECT_TRUE(result.outgoing_msgs.empty());
}

TEST(ServiceResultTest, MultipleOutgoingMessages) {
    ServiceResult result;
    result.outgoing_msgs.push_back("msg1");
    result.outgoing_msgs.push_back("msg2");
    result.outgoing_msgs.push_back("msg3");
    
    EXPECT_EQ(result.outgoing_msgs.size(), 3);
    EXPECT_EQ(result.outgoing_msgs[0], "msg1");
    EXPECT_EQ(result.outgoing_msgs[1], "msg2");
    EXPECT_EQ(result.outgoing_msgs[2], "msg3");
}

TEST(ServiceResultTest, SessionActionClose) {
    ServiceResult result;
    result.action = SessionAction::Close;
    EXPECT_EQ(result.action, SessionAction::Close);
}

TEST(ServiceResultTest, SessionActionError) {
    ServiceResult result;
    result.action = SessionAction::Error;
    EXPECT_EQ(result.action, SessionAction::Error);
}

// ============================================================================
// Custom Service Handler Tests
// ============================================================================

class CustomServiceHandler : public IServiceHandler {
public:
    int message_count = 0;
    
    ServiceResult onMessage(std::string msg) override {
        ServiceResult result;
        message_count++;
        
        if (msg == "shutdown") {
            result.action = SessionAction::Close;
            result.outgoing_msgs.push_back("Closing connection");
        } else if (msg == "error") {
            result.action = SessionAction::Error;
            result.outgoing_msgs.push_back("An error occurred");
        } else {
            result.action = SessionAction::Continue;
            result.outgoing_msgs.push_back("Echo: " + msg);
        }
        
        return result;
    }
};

class CustomHandlerTest : public ::testing::Test {
protected:
    CustomServiceHandler handler_;
};

TEST_F(CustomHandlerTest, EchoMessage) {
    ServiceResult result = handler_.onMessage("hello");
    
    EXPECT_EQ(handler_.message_count, 1);
    EXPECT_EQ(result.action, SessionAction::Continue);
    EXPECT_EQ(result.outgoing_msgs[0], "Echo: hello");
}

TEST_F(CustomHandlerTest, ShutdownCommand) {
    ServiceResult result = handler_.onMessage("shutdown");
    
    EXPECT_EQ(handler_.message_count, 1);
    EXPECT_EQ(result.action, SessionAction::Close);
    EXPECT_EQ(result.outgoing_msgs[0], "Closing connection");
}

TEST_F(CustomHandlerTest, ErrorCommand) {
    ServiceResult result = handler_.onMessage("error");
    
    EXPECT_EQ(handler_.message_count, 1);
    EXPECT_EQ(result.action, SessionAction::Error);
    EXPECT_EQ(result.outgoing_msgs[0], "An error occurred");
}

TEST_F(CustomHandlerTest, MultipleMessages) {
    handler_.onMessage("msg1");
    handler_.onMessage("msg2");
    ServiceResult result = handler_.onMessage("msg3");
    
    EXPECT_EQ(handler_.message_count, 3);
    EXPECT_EQ(result.outgoing_msgs[0], "Echo: msg3");
}

// ============================================================================
// SessionAction Enum Tests
// ============================================================================

TEST(SessionActionTest, EnumValues) {
    EXPECT_EQ(static_cast<int>(SessionAction::Continue), 0);
    EXPECT_EQ(static_cast<int>(SessionAction::Close), 1);
    EXPECT_EQ(static_cast<int>(SessionAction::Error), 2);
}
