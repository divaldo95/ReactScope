#include "OscilloscopeServer.hpp"
#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <exception>
#include <iostream>
#include <random>
#include <thread>
#include <vector>

// Constants for the simulation
const int CHANNELS = 8;
const int SAMPLES = 128;
const int ADC_MAX = 4095;
const int ADC_CENTER = 2048;

std::atomic<bool> g_keepRunning(true);

void signalHandler(int signum)
{
    std::cout << "Shutting down..." << std::endl;
    g_keepRunning = false;
}

// Generate some sample for simulation
float generateSample(int ch, float time, float amplitude)
{
    // Add some random noise for realism
    float noise = (rand() % 100 - 50) * 0.1f;

    // Different wave shapes for different channels
    switch (ch % 4)
    {
    case 0:
        return ADC_CENTER + (sin(time) * amplitude) + noise; // Sine
    case 1:
        return ADC_CENTER + (cos(time * 2) * amplitude) + noise; // Fast Cosine
    case 2:
        return ADC_CENTER + ((sin(time) > 0 ? 1 : -1) * amplitude) + noise; // Square
    case 3:
        return ADC_CENTER + (sin(time) * sin(time * 5) * amplitude) + noise; // AM Modulated
    }
    return ADC_CENTER;
}

void printUsage(const char *progName)
{
    std::cout << "Usage: " << progName << " [options]\n"
              << "Options:\n"
              << "  -p <port>       Set the listening port (default: 8080)\n";
}

int main(int argc, char **argv)
{
    std::signal(SIGINT, signalHandler);
    int port = 8080;

    for (int i = 1; i < argc; ++i)
    {
        std::string arg = argv[i];

        // Change port
        if (arg == "-p")
        {
            if (i + 1 < argc)
            {
                try
                {
                    port = std::stoi(argv[++i]); // Increment i to skip value
                }
                catch (...)
                {
                    std::cerr << "Error: Invalid port number." << std::endl;
                    return 1;
                }
            }
            else
            {
                std::cerr << "Error: -p requires a port argument." << std::endl;
                return 1;
            }
        }
        else if (arg == "-h" || arg == "--help")
        {
            printUsage(argv[0]);
            return 0;
        }
        // Case E: Unknown Argument
        else
        {
            std::cerr << "Unknown argument: " << arg << std::endl;
            printUsage(argv[0]);
            return 1;
        }
    }

    OscilloscopeServer server(port);

    try
    {
        server.run();
    }
    catch (const std::exception &ex)
    {
        std::cout << ex.what();
        server.stop();
        exit(-1);
    }

    std::vector<uint16_t> tx_buffer(CHANNELS * SAMPLES);

    // For simulation
    std::vector<float> phases(CHANNELS, 0.0f);

    std::cout << "Starting main loop..." << std::endl;

    while (g_keepRunning)
    {
        // Get the config, users can change this on the frontend
        SystemState state = server.getState();

        if (!state.isRunning)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }

        // Only for simulation
        // Ezt a részt ki lehet gyomlálni és berakni a kiolvasást ide
        // Az adatokat be kell dobálni a tx_buffer-be: ch0 n mintája, ch1 n
        // mintája, stb...

        int delays[] = {1, 5, 10, 20, 50, 100};
        int sleepTime = delays[state.timeBaseIndex];
        float timeStep = 0.1f * (state.timeBaseIndex + 1); // Step size for sine calculation

        bool triggered = false;
        // Check if our primary trigger source is enabled
        int trigSource = 0;
        if (!state.trigger.sources.empty())
            trigSource = state.trigger.sources[0];

        float targetLevel = (float)state.trigger.level;
        float currentAmp = 1000.0f / state.channels[trigSource].voltDiv;

        float normalized = (targetLevel - ADC_CENTER) / currentAmp;
        if (normalized > 1.0f)
            normalized = 1.0f;
        if (normalized < -1.0f)
            normalized = -1.0f;

        phases[trigSource] = asin(normalized);
        if (state.trigger.slope == "FALLING")
            phases[trigSource] += 3.14159f;

        // Generate Data
        for (int i = 0; i < SAMPLES; ++i)
        {
            for (int ch = 0; ch < CHANNELS; ++ch)
            {
                if (!state.channels[ch].enabled)
                {
                    tx_buffer[(ch * SAMPLES) + i] = ADC_CENTER;
                    continue;
                }

                float gain = 1.0f / state.channels[ch].voltDiv;
                float amplitude = 1000.0f * gain;

                float val = generateSample(ch, phases[ch], amplitude);

                if (val < 0)
                    val = 0;
                if (val > ADC_MAX)
                    val = ADC_MAX;

                tx_buffer[(ch * SAMPLES) + i] = static_cast<uint16_t>(val);

                phases[ch] += timeStep;
            }
        }

        // Egészen idáig generálás van csak

        // Adatok küldése
        server.sendWaveforms(tx_buffer.data(), tx_buffer.size() * sizeof(uint16_t));

        std::this_thread::sleep_for(std::chrono::milliseconds(sleepTime));
    }

    std::cout << "Stopping Server..." << std::endl;
    server.stop();
    std::cout << "Done" << std::endl;

    return 0;
}