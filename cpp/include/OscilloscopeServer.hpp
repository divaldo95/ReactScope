#pragma once

#include "mongoose.h" // Include Mongoose header
#include <map>
#include <mutex>
#include <nlohmann/json.hpp>
#include <set>
#include <thread>
#include <vector>

using json = nlohmann::json;

struct ChannelState
{
    bool enabled = true;
    float voltDiv = 1.0f;
    int offset = 0;
};

struct TriggerState
{
    int level = 2048;
    std::string slope = "RISING";
    std::string mode = "OR";
    std::vector<int> sources = {0};
};

struct VerticalScaleState
{
    int mode = 0;
    int min = 0;
    int max = 4096;
};

struct SystemState
{
    bool isRunning = true;
    int timeBaseIndex = 2;
    TriggerState trigger;
    VerticalScaleState vScale;
    std::map<int, ChannelState> channels;

    SystemState()
    {
        for (int i = 0; i < 8; i++)
            channels[i] = ChannelState();
    }
};

class OscilloscopeServer
{
  public:
    OscilloscopeServer(int port);
    ~OscilloscopeServer();

    void run();
    void stop();
    void sendWaveforms(const uint16_t *data, size_t size);
    SystemState getState();

  private:
    int m_port;
    bool m_exit = false;
    std::thread m_serverThread;

    // Mongoose specific
    struct mg_mgr m_mgr;
    static void ev_handler(struct mg_connection *c, int ev, void *ev_data);

    const std::string m_docRoot = "./www";
    SystemState m_state;
    std::mutex m_stateLock;

    // We store connections to broadcast
    std::set<struct mg_connection *> m_connections;
    std::mutex m_conLock;

    void handleHttp(struct mg_connection *c, struct mg_http_message *hm);
    void handleWsMessage(struct mg_connection *c, struct mg_ws_message *wm);

    void processCommand(const json &cmd);
    void broadcastJSON(const json &j);
};