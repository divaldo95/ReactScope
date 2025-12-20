#include "OscilloscopeServer.hpp"
#include <iostream>

OscilloscopeServer::OscilloscopeServer(int port) : m_port(port)
{
  m_server.clear_access_channels(websocketpp::log::alevel::all);
  m_server.init_asio();

  m_server.set_open_handler([this](ConnectionHdl hdl) { this->onOpen(hdl); });
  m_server.set_close_handler([this](ConnectionHdl hdl) { this->onClose(hdl); });
  m_server.set_message_handler(
      [this](ConnectionHdl hdl, Server::message_ptr msg)
      { this->onMessage(hdl, msg); });

  // Register the HTTP handler
  m_server.set_http_handler([this](ConnectionHdl hdl) { this->onHttp(hdl); });
}

OscilloscopeServer::~OscilloscopeServer() { stop(); }

void OscilloscopeServer::run()
{
  m_server.listen(m_port);
  m_server.start_accept();
  m_serverThread = std::thread([this]() { m_server.run(); });
  std::cout << "Server listening on port " << m_port << std::endl;
}

void OscilloscopeServer::stop()
{
  m_server.stop();
  if (m_serverThread.joinable())
    m_serverThread.join();
}

SystemState OscilloscopeServer::getState()
{
  std::lock_guard<std::mutex> guard(m_stateLock);
  return m_state;
}

void OscilloscopeServer::onOpen(ConnectionHdl hdl)
{
  {
    std::lock_guard<std::mutex> guard(m_conLock);
    m_connections.insert(hdl);
  }
  std::cout << "Client Connected. Sending State..." << std::endl;

  json j;
  j["type"] = "INITIAL_STATE";

  std::lock_guard<std::mutex> guard(m_stateLock);
  j["running"] = m_state.isRunning;
  j["timeIdx"] = m_state.timeBaseIndex;

  // Serialize Trigger
  j["trigger"] = {{"level", m_state.trigger.level},
                  {"slope", m_state.trigger.slope},
                  {"mode", m_state.trigger.mode},
                  {"sources", m_state.trigger.sources}};

  // Serialize Vertical Scale
  j["vScale"] = {{"mode", m_state.vScale.mode},
                 {"min", m_state.vScale.min},
                 {"max", m_state.vScale.max}};

  // Serialize Channels
  std::vector<json> chList;
  for (auto const &[id, ch] : m_state.channels)
  {
    chList.push_back({{"id", id},
                      {"enabled", ch.enabled},
                      {"voltDiv", ch.voltDiv},
                      {"offset", ch.offset}});
  }
  j["channels"] = chList;

  sendJSON(hdl, j);
}

void OscilloscopeServer::onClose(ConnectionHdl hdl)
{
  std::lock_guard<std::mutex> guard(m_conLock);
  m_connections.erase(hdl);
}

void OscilloscopeServer::onMessage(ConnectionHdl hdl, Server::message_ptr msg)
{
  if (msg->get_opcode() == websocketpp::frame::opcode::text)
  {
    try
    {
      auto j = json::parse(msg->get_payload());
      processCommand(j);
    }
    catch (const std::exception &e)
    {
      std::cerr << "JSON Error: " << e.what() << std::endl;
    }
  }
}

void OscilloscopeServer::processCommand(const json &cmd)
{
  std::lock_guard<std::mutex> guard(m_stateLock);
  std::string type = cmd.value("cmd", "");

  // --- UPDATE STATE ---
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
  {
    std::cout << "Unknown command received: " << cmd.dump() << std::endl;
    return; // Don't broadcast unknown garbage
  }

  // --- BROADCAST ---
  // Ha több helyen is meg van nyitva a gui akkor szinkronizálja a beállításokat
  json update = cmd;
  update["type"] = "UPDATE";
  broadcastJSON(update);
}

void OscilloscopeServer::broadcastJSON(const json &j)
{
  std::lock_guard<std::mutex> guard(m_conLock);
  std::string payload = j.dump();
  for (auto &hdl : m_connections)
  {
    m_server.send(hdl, payload, websocketpp::frame::opcode::text);
  }
}

void OscilloscopeServer::sendJSON(ConnectionHdl hdl, const json &j)
{
  m_server.send(hdl, j.dump(), websocketpp::frame::opcode::text);
}

void OscilloscopeServer::sendWaveforms(const uint16_t *data, size_t size)
{
  std::lock_guard<std::mutex> guard(m_conLock);
  for (auto &hdl : m_connections)
  {
    m_server.send(hdl, data, size, websocketpp::frame::opcode::binary);
  }
}

std::string getMimeType(const std::string &path)
{
  if (path.find(".html") != std::string::npos)
    return "text/html";
  if (path.find(".js") != std::string::npos)
    return "application/javascript";
  if (path.find(".css") != std::string::npos)
    return "text/css";
  if (path.find(".json") != std::string::npos)
    return "application/json";
  if (path.find(".png") != std::string::npos)
    return "image/png";
  if (path.find(".ico") != std::string::npos)
    return "image/x-icon";
  return "text/plain";
}

void OscilloscopeServer::onHttp(ConnectionHdl hdl)
{
  Server::connection_ptr con = m_server.get_con_from_hdl(hdl);
  std::string path = con->get_resource();

  // Default to index.html if root is requested
  if (path == "/")
  {
    path = "/index.html";
  }

  // Construct full file path
  std::string fullPath = m_docRoot + path;

  std::ifstream file(fullPath, std::ios::binary);

  if (file)
  {
    // File found: Read it and send response
    std::stringstream buffer;
    buffer << file.rdbuf();

    con->set_body(buffer.str());
    con->set_status(websocketpp::http::status_code::ok);
    con->replace_header("Content-Type", getMimeType(path));
  }
  else
  {
    // File not found: 404
    con->set_body("404 Not Found");
    con->set_status(websocketpp::http::status_code::not_found);
  }
}