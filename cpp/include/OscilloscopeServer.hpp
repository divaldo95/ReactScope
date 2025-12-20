#pragma once

#include <fstream>
#include <map>
#include <mutex>
#include <nlohmann/json.hpp>
#include <set>
#include <thread>
#include <vector>
#include <websocketpp/config/asio_no_tls.hpp>
#include <websocketpp/server.hpp>

using json = nlohmann::json;
using Server = websocketpp::server<websocketpp::config::asio>;
using ConnectionHdl = websocketpp::connection_hdl;

// --- STATE STRUCTURES ---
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
    int mode = 0; // 0=Fixed (12-bit), 1=Auto, 2=Manual
    int min = 0;
    int max = 4096;
};

struct SystemState
{
    bool isRunning = true;
    int timeBaseIndex = 2;
    TriggerState trigger;
    VerticalScaleState vScale; // <--- NEW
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
    Server m_server;
    std::thread m_serverThread;

    // Path to the React build folder (relative to executable)
    const std::string m_docRoot = "./www";

    SystemState m_state;
    std::mutex m_stateLock;
    std::set<ConnectionHdl, std::owner_less<ConnectionHdl>> m_connections;
    std::mutex m_conLock;

    void onOpen(ConnectionHdl hdl);
    void onClose(ConnectionHdl hdl);
    void onMessage(ConnectionHdl hdl, Server::message_ptr msg);

    void onHttp(ConnectionHdl hdl);

    void processCommand(const json &cmd);
    void broadcastJSON(const json &j);
    void sendJSON(ConnectionHdl hdl, const json &j);
};