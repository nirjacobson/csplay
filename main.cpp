#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <limits>
#include <cstdlib>
#include <cstdio>
#include <fcntl.h>
#include <fstream>

#ifdef _WIN32
#include <conio.h>
#include <io.h>
#else
#include <sys/types.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#endif

#include "chromasound/emu/audio_output.h"
#include "chromasound/chromasound.h"
#include "chromasound/chromasound_emu.h"
#ifdef __linux__
#include "chromasound/chromasound_direct.h"
#endif
#include "formats/gd3.h"

#define READ_END    0
#define WRITE_END   1

#ifdef _WIN32

bool fileExists(const char* path) {
    return _access(path, 0) == 0;
}

// The console needs no setup: _getch() neither waits for Enter nor echoes
void setUpTerminal() {}
void restoreTerminal() {}

// Returns false if no key is waiting
bool readKey(char& c) {
    if (!_kbhit()) return false;

    c = static_cast<char>(_getch());
    return true;
}

#else

bool fileExists(const char* path) {
    return access(path, F_OK) == 0;
}

struct termios originalTerminal;

// Makes keys readable one at a time, without waiting and without echo
void setUpTerminal() {
    fcntl(STDIN_FILENO, F_SETFL, O_NONBLOCK);

    tcgetattr(STDIN_FILENO, &originalTerminal);
    struct termios t = originalTerminal;
    t.c_lflag &= ~ICANON;
    t.c_lflag &= ~ECHO;
    tcsetattr(STDIN_FILENO, TCSANOW, &t);
}

void restoreTerminal() {
    tcsetattr(STDIN_FILENO, TCSANOW, &originalTerminal);
}

// Returns false if no key is waiting
bool readKey(char& c) {
    return read(STDIN_FILENO, &c, 1) == 1;
}

#endif

char* getCmdOption(char** begin, char** end, const std::string& option) {
    char** itr = std::find(begin, end, option);
    if (itr != end && ++itr != end) {
        return *itr;
    }
    return 0;
}

bool cmdOptionExists(char** begin, char** end, const std::string& option) {
    return std::find(begin, end, option) != end;
}

bool isVgm(const std::string& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file || file.tellg() < 0x40) return false;

    char magic[4];
    file.seekg(0);

    return file.read(magic, sizeof(magic)) && std::string(magic, sizeof(magic)) == "Vgm ";
}

bool isRaspberryPi() {
    std::ifstream ifstream("/proc/cpuinfo");

    std::string line;
    while (std::getline(ifstream, line)) {
        if (line.starts_with("Model")) {
            if (line.find("Raspberry Pi") != std::string::npos) {
                ifstream.close();
                return true;
            }
        }
    }

    ifstream.close();
    return false;
}

void usage() {
    std::cout << "Usage: csplay [options] [files]" << std::endl << std::endl;

    std::cout << "Options:" << std::endl;

    std::cout << std::left << std::setw(20) <<  "\t-emu";
    std::cout << "Play using the Chromasound emulator (default)." << std::endl;

    if (isRaspberryPi()) {
        std::cout << std::endl;
        std::cout << std::left << std::setw(20) <<  "\t-direct";
        std::cout << "Play using a Chromasound Direct HAT";
        std::cout << std::endl << std::endl;
    }

    std::cout << std::endl;
    std::cout << std::left << std::setw(20) <<  "\t-emu-devices";
    std::cout << "List the sound devices by index" << std::endl;

    std::cout << std::endl;
    std::cout << std::left << std::setw(20) <<  "\t-device <index>";
    std::cout << "Play on the device with this index (-emu only)" << std::endl;
}

// Silences the messages ALSA prints while devices are probed.
// Returns the descriptor to pass to restoreStderr().
int muteStderr() {
#ifdef _WIN32
    int stderrOld = _dup(_fileno(stderr));
    int devNull = _open("NUL", _O_WRONLY);
    _dup2(devNull, _fileno(stderr));
    _close(devNull);
#else
    int stderrOld = dup(STDERR_FILENO);
    int devNull = open("/dev/null", O_WRONLY);
    dup2(devNull, STDERR_FILENO);
    close(devNull);
#endif

    return stderrOld;
}

void restoreStderr(int stderrOld) {
#ifdef _WIN32
    _dup2(stderrOld, _fileno(stderr));
    _close(stderrOld);
#else
    dup2(stderrOld, STDERR_FILENO);
    close(stderrOld);
#endif
}

int listDevices() {
    AudioOutput<int16_t>* audioOutput = AudioOutput<int16_t>::instance();

    int stderrOld = muteStderr();
    audioOutput->init();
    restoreStderr(stderrOld);

    if (!audioOutput->isInited()) {
        std::cerr << "Could not initialize audio" << std::endl;
        return 1;
    }

    std::vector<std::string> devices = audioOutput->devices();
    for (size_t i = 0; i < devices.size(); i++) {
        std::cout << i << ": " << devices[i] << std::endl;
    }

    audioOutput->destroy();

    return 0;
}

char* pcmToVgm(const char* path, size_t* vgmSize) {
    FILE* pcmFile = fopen(path, "rb");

    fseek(pcmFile, 0, SEEK_END);
    size_t pcmSize = ftell(pcmFile);
    fseek(pcmFile, 0, SEEK_SET);

    char* pcmData = new char[pcmSize];

    size_t bytesRead = 0;
    while (bytesRead < pcmSize) {
        bytesRead += fread(pcmData + bytesRead, 1, pcmSize - bytesRead, pcmFile);
    }

    fclose(pcmFile);

    *vgmSize = 128 + (pcmSize / 2) + 7;

    char* vgm = new char[*vgmSize];

    VGM::generateHeader(vgm, *vgmSize - 128, pcmSize, 0, 0, false);

    vgm[128] = 0x97;
    vgm[129] = 0xFE;
    *(uint32_t*)&vgm[130] = pcmSize / 2;

    for (size_t i = 0, j = 0; i < pcmSize; i += 2, j++) {
        vgm[134 + j] = pcmData[i];
    }

    vgm[*vgmSize - 1] = 0x66;

    delete[] pcmData;

    return vgm;
}

int main(int argc, char *argv[])
{
    if (cmdOptionExists(argv, argv + argc, "-emu-devices")) {
        return listDevices();
    }

    if (argc < 2 || !fileExists(argv[argc - 1])) {
        usage();
        return 0;
    }

    int deviceIndex = -1;
    if (cmdOptionExists(argv, argv + argc, "-device")) {
        if (cmdOptionExists(argv, argv + argc, "-direct")) {
            std::cerr << "-device can only be used with -emu" << std::endl;
            return 1;
        }

        const char* value = getCmdOption(argv, argv + argc, "-device");
        const char* end = value ? value + strlen(value) : nullptr;

        if (!value || std::from_chars(value, end, deviceIndex).ptr != end || deviceIndex < 0) {
            std::cerr << "-device needs a device index, as shown by -emu-devices" << std::endl;
            return 1;
        }
    }

    AudioOutput<int16_t>* audioOutput = nullptr;
    Chromasound* chromasound;

    setUpTerminal();

    int i = 1;

    if (cmdOptionExists(argv, argv + argc, "-direct")) {
        i++;
    }
    if (cmdOptionExists(argv, argv + argc, "-emu")) {
        i++;
    }
    if (deviceIndex >= 0) {
        i += 2;
    }

    bool direct = false;
#ifdef __linux__
    direct = isRaspberryPi() && cmdOptionExists(argv, argv + argc, "-direct");
    if (direct) {
        chromasound = new Chromasound_Direct;
    }
#endif

    if (!direct) {
        chromasound = new Chromasound_Emu;
        audioOutput = AudioOutput<int16_t>::instance();

        int stderr_old = muteStderr();

        audioOutput->init();
        audioOutput->producer(dynamic_cast<Chromasound_Emu*>(chromasound));

        if (deviceIndex >= 0) {
            std::vector<std::string> devices = audioOutput->devices();

            // Only the chosen device will do: no falling back to another
            if (deviceIndex < static_cast<int>(devices.size())) {
                audioOutput->open(devices[deviceIndex], 1024);
                audioOutput->start();
            }
        } else if (audioOutput->isInited() && audioOutput->defaultDeviceIndex() >= 0) {
            audioOutput->open(audioOutput->defaultDevice(), 1024);
            audioOutput->start();

            // Without the PulseAudio/PipeWire plugin, the default may be a raw
            // hardware device that can't play at our sample rate
            if (!audioOutput->isRunning()) {
                audioOutput->open("sysdefault", 1024);
                audioOutput->start();
            }
        }

        restoreStderr(stderr_old);

        if (!audioOutput->isRunning()) {
            if (deviceIndex >= 0) {
                fprintf(stderr, "Could not play on device %d. See -emu-devices.\n", deviceIndex);
            } else {
                fprintf(stderr, "Could not open an audio device. Is another program using it?\n");
            }
            restoreTerminal();
            return 1;
        }
    }

    const int firstFile = i;

    for (; i < argc; i++) {
        std::filesystem::path p = argv[i];
        std::error_code error;
        std::filesystem::path canonicalPath = std::filesystem::canonical(p, error);
        if (error) {
            std::cerr << "No such file: " << argv[i] << std::endl;
            continue;
        }
        std::string realPath = canonicalPath.string();

        if (!realPath.ends_with("pcm") && !isVgm(realPath)) {
            std::cerr << "Not an uncompressed VGM file: " << argv[i] << std::endl;
            continue;
        }

        FILE* vgmFile = nullptr;
        char* vgm = nullptr;
        size_t vgmSize;

        if (realPath.ends_with("pcm")) {
            vgm = pcmToVgm(realPath.c_str(), &vgmSize);
        }

        if (!vgm) {
            GD3 gd3 = GD3::parseGd3(realPath);

            std::cout << gd3.title() << std::endl;
            std::cout << gd3.game() << std::endl;
            std::cout << gd3.author() << std::endl;
            std::cout << gd3.releaseDate() << std::endl << std::endl;

            vgmFile = fopen(realPath.c_str(), "rb");

            fseek(vgmFile, 0, SEEK_END);
            vgmSize = ftell(vgmFile);
            fseek(vgmFile, 0, SEEK_SET);

            // Zeroed padding, in case the last command is cut off
            vgm = new char[vgmSize + 16]();

            size_t bytesRead = 0;
            while (bytesRead < vgmSize) {
                bytesRead += fread(vgm + bytesRead, 1, vgmSize - bytesRead, vgmFile);
            }
        } else {
            std::cout << canonicalPath.filename().string() << std::endl << std::endl;
        }

        chromasound->play(vgm, vgmSize, 0, 0);

        std::chrono::steady_clock::time_point timer;
        bool quit = false;
        while (true) {
            auto now = std::chrono::steady_clock::now();

            if (timer == std::chrono::steady_clock::time_point() || now - timer >= std::chrono::milliseconds(500)) {
                uint32_t time = chromasound->position();

                int minutes = (time / 44100) / 60;
                int seconds = (time / 44100) % 60;

                std::cout << "\r";
                std::cout << std::setfill('0') << std::setw(2) << minutes;
                std::cout << ":";
                std::cout << std::setfill('0') << std::setw(2) << seconds;
                std::cout << " ";
                fflush(stdout);
                timer = now;
            }

            char c;
            if (readKey(c)) {
                if (c == 'q') {
                    quit = true;
                    break;
                } else if (c == 'p') {
                    quit = false;
                    // The loop increments i again
                    i = std::max(firstFile, i - 1) - 1;
                    break;
                } else if (c == 'n') {
                    quit = false;
                    break;
                } else if (c == ' ') {
                    if (chromasound->isPaused()) {
                        chromasound->play();
                    } else {
                        chromasound->pause();
                    }
                }
            }
        }

        std::cout << std::endl << std::endl;
        fflush(stdout);
        
        chromasound->stop();

        delete[] vgm;
        if (vgmFile) fclose(vgmFile);

        if (quit) {
            break;
        }
    }

    if (audioOutput) audioOutput->stop();
    if (audioOutput) audioOutput->destroy();

    delete chromasound;

    restoreTerminal();

    return 0;
}
