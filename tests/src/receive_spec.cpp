#include "BDDTest.h"
#include "Buffer.h"
#include "PubSubClient.h"
#include "ShimClient.h"
#include "trace.h"

// If this is changed to > 128 then the publish packet below
// is no longer valid as it assumes the remaining length
// is a single-byte. Don't make that mistake like I just
// did and lose a whole evening tracking down the issue.
#define PUBLISH_LEN 80

byte server[] = {172, 16, 0, 2};

bool callback_called = false;
char lastTopic[1024];
char lastPayload[1024];
size_t lastLength;

// function declarations
void callback(char* topic, uint8_t* payload, size_t plength);
void reset_callback();
int test_receive_callback();
int test_receive_timeout_mid_packet();
int test_receive_stream();
int test_receive_max_sized_message();
int test_drop_invalid_remaining_length_message();
int test_receive_oversized_message();
int test_resize_buffer1();
int test_resize_buffer2();
int test_receive_oversized_stream_message();
int test_receive_qos1();
int test_receive_qos2();

void reset_callback() {
    callback_called = false;
    lastTopic[0] = '\0';
    lastPayload[0] = '\0';
    lastLength = 0;
}

void callback(char* topic, uint8_t* payload, size_t plength) {
    TRACE("Callback received topic=[" << topic << "] plength=" << plength << "\n")
    callback_called = true;
    strcpy(lastTopic, topic);
    memcpy(lastPayload, payload, plength);
    lastLength = plength;
}

int test_receive_callback() {
    IT("receives a callback message");
    reset_callback();

    ShimClient shimClient;
    shimClient.setAllowConnect(true);

    byte connack[] = {0x20, 0x02, 0x00, 0x00};
    shimClient.respond(connack, sizeof(connack));

    PubSubClient client(server, 1883, callback, shimClient);
    bool rc = client.connect("client_test1");
    IS_TRUE(rc);

    byte publish[] = {0x30, 0xe, 0x0, 0x5, 0x74, 0x6f, 0x70, 0x69, 0x63, 0x70, 0x61, 0x79, 0x6c, 0x6f, 0x61, 0x64};
    shimClient.respond(publish, sizeof(publish));

    rc = client.loop();

    IS_TRUE(rc);

    IS_TRUE(callback_called);
    IS_TRUE(strcmp(lastTopic, "topic") == 0);
    IS_TRUE(memcmp(lastPayload, "payload", 7) == 0);
    IS_TRUE(lastLength == 7);

    IS_FALSE(shimClient.error());

    END_IT
}

int test_receive_timeout_mid_packet() {
    IT("disconnects when a packet read times out");
    reset_callback();

    ShimClient shimClient;
    shimClient.setAllowConnect(true);

    byte connack[] = {0x20, 0x02, 0x00, 0x00};
    shimClient.respond(connack, sizeof(connack));

    PubSubClient client(server, 1883, callback, shimClient);
    client.setSocketTimeout(1);
    IS_TRUE(client.connect("client_test1"));

    byte partialPublish[] = {0x30, 0x04};
    shimClient.respond(partialPublish, sizeof(partialPublish));

    IS_FALSE(client.loop());
    IS_FALSE(client.connected());
    IS_TRUE(client.state() == MQTT_CONNECTION_TIMEOUT);
    IS_FALSE(callback_called);
    IS_FALSE(shimClient.connected());

    END_IT
}

int test_receive_stream() {
    IT("receives a streamed callback message");
    reset_callback();

    Stream stream;
    uint8_t payload[] = "payload";
    stream.expect(payload, sizeof(payload) - 1);

    ShimClient shimClient;
    shimClient.setAllowConnect(true);

    byte connack[] = {0x20, 0x02, 0x00, 0x00};
    shimClient.respond(connack, sizeof(connack));

    PubSubClient client(server, 1883, callback, shimClient, stream);
    bool rc = client.connect("client_test1");
    IS_TRUE(rc);

    byte publish[] = {0x30, 0xe, 0x0, 0x5, 0x74, 0x6f, 0x70, 0x69, 0x63, 0x70, 0x61, 0x79, 0x6c, 0x6f, 0x61, 0x64};
    shimClient.respond(publish, sizeof(publish));

    rc = client.loop();

    IS_TRUE(rc);

    IS_TRUE(callback_called);
    IS_TRUE(strcmp(lastTopic, "topic") == 0);
    IS_TRUE(lastLength == 7);

    IS_FALSE(stream.error());
    IS_FALSE(shimClient.error());

    END_IT
}

int test_receive_max_sized_message() {
    IT("receives an max-sized message");
    reset_callback();

    ShimClient shimClient;
    shimClient.setAllowConnect(true);

    byte connack[] = {0x20, 0x02, 0x00, 0x00};
    shimClient.respond(connack, sizeof(connack));

    PubSubClient client(server, 1883, callback, shimClient);
    IS_TRUE(client.setBufferSize(PUBLISH_LEN));
    bool rc = client.connect("client_test1");
    IS_TRUE(rc);

    byte publish[] = {0x30, PUBLISH_LEN - 2, 0x0, 0x5, 0x74, 0x6f, 0x70, 0x69, 0x63, 0x70, 0x61, 0x79, 0x6c, 0x6f, 0x61, 0x64};
    byte bigPublish[PUBLISH_LEN];
    memset(bigPublish, 'A', PUBLISH_LEN);
    bigPublish[PUBLISH_LEN - 1] = 'B';
    memcpy(bigPublish, publish, sizeof(publish));
    shimClient.respond(bigPublish, PUBLISH_LEN);

    rc = client.loop();

    IS_TRUE(rc);

    IS_TRUE(callback_called);
    IS_TRUE(strcmp(lastTopic, "topic") == 0);
    IS_TRUE(lastLength == PUBLISH_LEN - 9);
    IS_TRUE(memcmp(lastPayload, bigPublish + 9, lastLength) == 0);

    IS_FALSE(shimClient.error());

    END_IT
}

int test_receive_oversized_message() {
    IT("drops an oversized message");
    reset_callback();

    ShimClient shimClient;
    shimClient.setAllowConnect(true);

    byte connack[] = {0x20, 0x02, 0x00, 0x00};
    shimClient.respond(connack, sizeof(connack));

    PubSubClient client(server, 1883, callback, shimClient);
    IS_TRUE(client.setBufferSize(PUBLISH_LEN - 1));
    bool rc = client.connect("client_test1");
    IS_TRUE(rc);

    byte publish[] = {0x30, PUBLISH_LEN - 2, 0x0, 0x5, 0x74, 0x6f, 0x70, 0x69, 0x63, 0x70, 0x61, 0x79, 0x6c, 0x6f, 0x61, 0x64};
    byte bigPublish[PUBLISH_LEN];
    memset(bigPublish, 'A', PUBLISH_LEN);
    bigPublish[PUBLISH_LEN - 1] = 'B';
    memcpy(bigPublish, publish, sizeof(publish));
    shimClient.respond(bigPublish, PUBLISH_LEN);

    rc = client.loop();

    IS_TRUE(rc);

    IS_FALSE(callback_called);
    IS_TRUE(client.connected());

    IS_FALSE(shimClient.error());

    END_IT
}

int test_drop_invalid_remaining_length_message() {
    IT("drops invalid remaining length message");
    reset_callback();

    ShimClient shimClient;
    shimClient.setAllowConnect(true);

    byte connack[] = {0x20, 0x02, 0x00, 0x00};
    shimClient.respond(connack, sizeof(connack));

    PubSubClient client(server, 1883, callback, shimClient);
    bool rc = client.connect("client_test1");
    IS_TRUE(rc);

    byte publish[] = {0x30, 0x92, 0x92, 0x92, 0x92, 0x01, 0x0, 0x5, 0x74, 0x6f, 0x70, 0x69, 0x63, 0x70, 0x61, 0x79, 0x6c, 0x6f, 0x61, 0x64};
    shimClient.respond(publish, sizeof(publish));

    rc = client.loop();

    IS_FALSE(rc);

    IS_FALSE(callback_called);

    IS_FALSE(shimClient.error());

    END_IT
}

int test_resize_buffer1() {
    IT("resizes the buffer");
    reset_callback();

    ShimClient shimClient;
    shimClient.setAllowConnect(true);

    byte connack[] = {0x20, 0x02, 0x00, 0x00};
    shimClient.respond(connack, sizeof(connack));

    PubSubClient client(server, 1883, callback, shimClient);

    // test to resize the buffer before connecting
    IS_TRUE(client.setBufferSize(MQTT_MIN_BUFFER_SIZE));
    IS_TRUE(client.setBufferSize(0));   // test to free the buffer
    IS_FALSE(client.setBufferSize(1));  // test to set the buffer size below the minimum
    IS_TRUE(client.setBufferSize(PUBLISH_LEN - 1));

    IS_TRUE(client.connect("client_test1"));

    // Setting the same buffer size again should always succeed
    IS_TRUE(client.setBufferSize(PUBLISH_LEN - 1));
    // Resize the buffer after connecting should fail (if the buffer size is changed)
    // IS_FALSE(client.setBufferSize(PUBLISH_LEN));  // TODO: Not yet implemented in PubSubClient3 V3. Implement with PubSubClient3 V4.

    IS_FALSE(shimClient.error());

    END_IT
}

int test_resize_buffer2() {
    IT("receives a message larger than the default maximum");
    reset_callback();

    ShimClient shimClient;
    shimClient.setAllowConnect(true);

    byte connack[] = {0x20, 0x02, 0x00, 0x00};
    shimClient.respond(connack, sizeof(connack));

    PubSubClient client(server, 1883, callback, shimClient);
    IS_TRUE(client.setBufferSize(PUBLISH_LEN - 1));
    IS_TRUE(client.connect("client_test1"));

    byte publish[] = {0x30, PUBLISH_LEN - 2, 0x0, 0x5, 0x74, 0x6f, 0x70, 0x69, 0x63, 0x70, 0x61, 0x79, 0x6c, 0x6f, 0x61, 0x64};
    byte bigPublish[PUBLISH_LEN];
    memset(bigPublish, 'A', PUBLISH_LEN);
    bigPublish[PUBLISH_LEN - 1] = 'B';
    memcpy(bigPublish, publish, sizeof(publish));
    shimClient.respond(bigPublish, PUBLISH_LEN);

    IS_TRUE(client.loop());

    // First message fails as it is too big
    IS_FALSE(callback_called);

    // Resize the buffer
    client.disconnect();
    IS_TRUE(client.setBufferSize(PUBLISH_LEN));

    shimClient.respond(connack, sizeof(connack));
    IS_TRUE(client.connect("client_test1"));

    shimClient.respond(bigPublish, PUBLISH_LEN);
    IS_TRUE(client.loop());

    IS_TRUE(callback_called);

    IS_TRUE(strcmp(lastTopic, "topic") == 0);
    IS_TRUE(lastLength == PUBLISH_LEN - 9);
    IS_TRUE(memcmp(lastPayload, bigPublish + 9, lastLength) == 0);

    IS_FALSE(shimClient.error());

    END_IT
}

int test_receive_oversized_stream_message() {
    IT("receive an oversized streamed message");
    reset_callback();

    Stream stream;

    ShimClient shimClient;
    shimClient.setAllowConnect(true);

    byte connack[] = {0x20, 0x02, 0x00, 0x00};
    shimClient.respond(connack, sizeof(connack));

    PubSubClient client(server, 1883, callback, shimClient, stream);
    IS_TRUE(client.setBufferSize(PUBLISH_LEN - 1));
    bool rc = client.connect("client_test1");
    IS_TRUE(rc);

    byte publish[] = {0x30, PUBLISH_LEN - 2, 0x0, 0x5, 0x74, 0x6f, 0x70, 0x69, 0x63, 0x70, 0x61, 0x79, 0x6c, 0x6f, 0x61, 0x64};

    byte bigPublish[PUBLISH_LEN];
    memset(bigPublish, 'A', PUBLISH_LEN);
    bigPublish[PUBLISH_LEN - 1] = 'B';
    memcpy(bigPublish, publish, sizeof(publish));

    shimClient.respond(bigPublish, PUBLISH_LEN);
    stream.expect(bigPublish + 9, PUBLISH_LEN - 9);

    rc = client.loop();

    IS_TRUE(rc);

    IS_TRUE(callback_called);
    IS_TRUE(strcmp(lastTopic, "topic") == 0);

    IS_TRUE(lastLength == PUBLISH_LEN - 10);

    IS_FALSE(stream.error());
    IS_FALSE(shimClient.error());

    END_IT
}

int test_receive_qos1() {
    IT("receives a qos1 message");
    reset_callback();

    ShimClient shimClient;
    shimClient.setAllowConnect(true);

    byte connack[] = {0x20, 0x02, 0x00, 0x00};
    shimClient.respond(connack, sizeof(connack));

    PubSubClient client(server, 1883, callback, shimClient);
    bool rc = client.connect("client_test1");
    IS_TRUE(rc);

    byte publish[] = {0x32, 0x10, 0x0, 0x5, 0x74, 0x6f, 0x70, 0x69, 0x63, 0x12, 0x34, 0x70, 0x61, 0x79, 0x6c, 0x6f, 0x61, 0x64};
    shimClient.respond(publish, sizeof(publish));

    byte puback[] = {0x40, 0x2, 0x12, 0x34};
    shimClient.expect(puback, sizeof(puback));

    rc = client.loop();

    IS_TRUE(rc);

    IS_TRUE(callback_called);
    IS_TRUE(strcmp(lastTopic, "topic") == 0);
    IS_TRUE(memcmp(lastPayload, "payload", 7) == 0);
    IS_TRUE(lastLength == 7);

    IS_FALSE(shimClient.error());

    END_IT
}

int test_receive_qos2() {
    IT("receives a qos2 message - responds PUBREC then PUBCOMP");
    reset_callback();

    ShimClient shimClient;
    shimClient.setAllowConnect(true);

    byte connack[] = {0x20, 0x02, 0x00, 0x00};
    shimClient.respond(connack, sizeof(connack));

    PubSubClient client(server, 1883, callback, shimClient);
    bool rc = client.connect("client_test1");
    IS_TRUE(rc);

    // QoS 2 PUBLISH from broker (0x34 = MQTTPUBLISH | QoS2 bits)
    // Fixed header 0x34, remaining length 0x10 (16), topic len 0x0005, topic "topic",
    // msgId 0x1234, payload "payload"
    byte publish[] = {0x34, 0x10, 0x0, 0x5, 0x74, 0x6f, 0x70, 0x69, 0x63, 0x12, 0x34, 0x70, 0x61, 0x79, 0x6c, 0x6f, 0x61, 0x64};
    shimClient.respond(publish, sizeof(publish));

    // Client must respond with PUBREC (0x50), remaining length 2, msgId 0x1234
    byte pubrec[] = {0x50, 0x02, 0x12, 0x34};
    shimClient.expect(pubrec, sizeof(pubrec));

    rc = client.loop();
    IS_TRUE(rc);
    IS_TRUE(callback_called);
    IS_TRUE(strcmp(lastTopic, "topic") == 0);
    IS_TRUE(memcmp(lastPayload, "payload", 7) == 0);
    IS_TRUE(lastLength == 7);
    IS_FALSE(shimClient.error());

    reset_callback();

    // Broker sends PUBREL (0x62 = MQTTPUBREL | bit1), remaining length 2, msgId 0x1234
    byte pubrel[] = {0x62, 0x02, 0x12, 0x34};
    shimClient.respond(pubrel, sizeof(pubrel));

    // Client must respond with PUBCOMP (0x70), remaining length 2, msgId 0x1234
    byte pubcomp[] = {0x70, 0x02, 0x12, 0x34};
    shimClient.expect(pubcomp, sizeof(pubcomp));

    rc = client.loop();
    IS_TRUE(rc);
    IS_FALSE(callback_called);  // callback must NOT fire again on PUBREL

    IS_FALSE(shimClient.error());

    END_IT
}

int main() {
    SUITE("Receive");
    test_receive_callback();
    test_receive_timeout_mid_packet();
    test_receive_stream();
    test_receive_max_sized_message();
    test_drop_invalid_remaining_length_message();
    test_receive_oversized_message();
    test_resize_buffer1();
    test_resize_buffer2();
    test_receive_oversized_stream_message();
    test_receive_qos1();
    test_receive_qos2();

    FINISH
}
