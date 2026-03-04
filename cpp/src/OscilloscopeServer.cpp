#include "OscilloscopeServer.hpp"

#include <iostream>

OscilloscopeServer::OscilloscopeServer(int port) : m_port(port)
{
    mg_mgr_init(&m_mgr);
}

OscilloscopeServer::~OscilloscopeServer()
{
    stop();
}

void OscilloscopeServer::ev_handler(struct mg_connection *c, int ev, void *ev_data)
{
    OscilloscopeServer *s = static_cast<OscilloscopeServer *>(c->fn_data);
    if (!s)
        return;

    if (ev == MG_EV_HTTP_MSG)
    {
        struct mg_http_message *hm = (struct mg_http_message *)ev_data;

        if (mg_strcmp(hm->uri, mg_str("/ws")) == 0)
        {
            mg_ws_upgrade(c, hm, NULL);
        }
        else
        {
            s->handleHttp(c, hm);
        }
    }
    else if (ev == MG_EV_WS_OPEN)
    {
        std::lock_guard<std::mutex> guard(s->m_conLock);
        s->m_connections.insert(c);

        // Send initial state immediately upon connection
        json j;
        j["type"] = "INITIAL_STATE";
        {
            std::lock_guard<std::mutex> sGuard(s->m_stateLock);
            j["running"] = s->m_state.isRunning;
            j["timeIdx"] = s->m_state.timeBaseIndex;
            j["trigger"] = {{"level", s->m_state.trigger.level},
                            {"slope", s->m_state.trigger.slope},
                            {"mode", s->m_state.trigger.mode},
                            {"sources", s->m_state.trigger.sources}};
            j["vScale"] = {
                {"mode", s->m_state.vScale.mode}, {"min", s->m_state.vScale.min}, {"max", s->m_state.vScale.max}};

            std::vector<json> chList;
            for (auto const &[id, ch] : s->m_state.channels)
            {
                chList.push_back({{"id", id}, {"enabled", ch.enabled}, {"voltDiv", ch.voltDiv}, {"offset", ch.offset}});
            }
            j["channels"] = chList;
        }
        std::string out = j.dump();
        mg_ws_send(c, out.c_str(), out.size(), WEBSOCKET_OP_TEXT);
    }
    else if (ev == MG_EV_WS_MSG)
    {
        struct mg_ws_message *wm = (struct mg_ws_message *)ev_data;
        s->handleWsMessage(c, wm);
    }
    else if (ev == MG_EV_CLOSE)
    {
        std::lock_guard<std::mutex> guard(s->m_conLock);
        s->m_connections.erase(c);
    }
}

void OscilloscopeServer::run()
{
    std::string url = "http://0.0.0.0:" + std::to_string(m_port);
    if (mg_http_listen(&m_mgr, url.c_str(), ev_handler, this) == NULL)
    {
        throw std::runtime_error("Failed to start Mongoose listener");
    }

    m_serverThread = std::thread([this]() {
        while (!m_exit)
        {
            mg_mgr_poll(&m_mgr, 50); // High-performance polling
        }
    });
    std::cout << "Mongoose Server listening on port " << m_port << std::endl;
}

void OscilloscopeServer::stop()
{
    m_exit = true;
    if (m_serverThread.joinable())
        m_serverThread.join();
    mg_mgr_free(&m_mgr);
}

SystemState OscilloscopeServer::getState()
{
    std::lock_guard<std::mutex> guard(m_stateLock);
    return m_state;
}

void OscilloscopeServer::handleHttp(struct mg_connection *c, struct mg_http_message *hm)
{
    struct mg_http_serve_opts opts = {.root_dir = m_docRoot.c_str()};
    mg_http_serve_dir(c, hm, &opts);
}

void OscilloscopeServer::handleWsMessage(struct mg_connection *c, struct mg_ws_message *wm)
{
    try
    {
        std::string payload(wm->data.buf, wm->data.len);
        auto j = json::parse(payload);
        processCommand(j);
    }
    catch (const std::exception &e)
    {
        std::cerr << "JSON Error: " << e.what() << std::endl;
    }
}

void OscilloscopeServer::processCommand(const json &cmd)
{
    std::lock_guard<std::mutex> guard(m_stateLock);
    std::string type = cmd.value("cmd", "");

    if (type == "START")
        m_state.isRunning = true;
    else if (type == "STOP")
        m_state.isRunning = false;
    else if (type == "SET_TIME")
        m_state.timeBaseIndex = cmd.value("index", 2);
    else if (type == "TOGGLE_CH")
    {
        int ch = cmd.value("ch", -1);
        if (ch >= 0)
            m_state.channels[ch].enabled = cmd.value("enabled", true);
    }
    else if (type == "SET_VOLT")
    {
        int ch = cmd.value("ch", -1);
        if (ch >= 0)
            m_state.channels[ch].voltDiv = cmd.value("val", 1.0f);
    }
    else if (type == "SET_OFFSET")
    {
        int ch = cmd.value("ch", -1);
        if (ch >= 0)
            m_state.channels[ch].offset = cmd.value("val", 0);
    }
    else if (type == "SET_TRIGGER")
    {
        m_state.trigger.mode = cmd.value("mode", "OR");
        m_state.trigger.level = cmd.value("level", 2048);
        m_state.trigger.slope = cmd.value("slope", "RISING");
        m_state.trigger.sources = cmd["sources"].get<std::vector<int>>();
    }
    else if (type == "SET_V_SCALE")
    {
        m_state.vScale.mode = cmd.value("mode", 0);
        m_state.vScale.min = cmd.value("min", 0);
        m_state.vScale.max = cmd.value("max", 4096);
    }
    else
        return;

    json update = cmd;
    update["type"] = "UPDATE";
    broadcastJSON(update);
}

void OscilloscopeServer::broadcastJSON(const json &j)
{
    std::string payload = j.dump();
    std::lock_guard<std::mutex> guard(m_conLock);
    for (auto c : m_connections)
    {
        mg_ws_send(c, payload.c_str(), payload.size(), WEBSOCKET_OP_TEXT);
    }
}

void OscilloscopeServer::sendWaveforms(const uint16_t *data, size_t size)
{
    std::lock_guard<std::mutex> guard(m_conLock);
    for (auto c : m_connections)
    {
        // Mongoose binary send
        mg_ws_send(c, (const char *)data, size, WEBSOCKET_OP_BINARY);
    }
}