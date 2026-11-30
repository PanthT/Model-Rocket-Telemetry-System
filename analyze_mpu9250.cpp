// Build: c++ -std=c++17 -Wall -Wextra -pedantic analyze_mpu9250.cpp -o mpu9250_stream
// Run:   ./mpu9250_stream /dev/cu.usbserial-...   (macOS USB serial port)
// Test:  ./mpu9250_stream - < sample.txt         (read from standard input)
#include <array>
#include <cerrno>
#include <cstring>
#include <iostream>
#include <sstream>
#include <string>

#include <fcntl.h>
#include <termios.h>
#include <unistd.h>

void print_sample(std::string line) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty() || line.front() == '#') return;

    // BMP.cpp sends 10 fields. The MPU9250 values are the final six.
    std::array<std::string, 10> fields;
    std::istringstream row(line);
    for (auto& field : fields) {
        if (!std::getline(row, field, ',') || field.empty()) return;
    }
    if (!row.eof() || fields[0].find_first_not_of("0123456789") != std::string::npos) {
        return;
    }

    std::cout << fields[0] << " ms"
              << " | acceleration (g) X=" << fields[4]
              << " Y=" << fields[5] << " Z=" << fields[6]
              << " | rotation rate (deg/s) X=" << fields[7]
              << " Y=" << fields[8] << " Z=" << fields[9] << std::endl;
}

bool configure_serial(int port) {
    termios settings{};
    if (tcgetattr(port, &settings) == -1) return false;

    cfmakeraw(&settings);
    settings.c_cflag |= CLOCAL | CREAD;
    settings.c_cc[VMIN] = 1;
    settings.c_cc[VTIME] = 0;

    return cfsetispeed(&settings, B115200) == 0 &&
           cfsetospeed(&settings, B115200) == 0 &&
           tcsetattr(port, TCSAFLUSH, &settings) == 0;
}

int main(int argc, char* argv[]) {
    if (argc != 2) {
        std::cerr << "Usage: " << argv[0] << " <serial-device | ->\n";
        return 1;
    }

    if (std::string(argv[1]) == "-") {
        for (std::string line; std::getline(std::cin, line);) print_sample(line);
        return std::cin.bad() ? 1 : 0;
    }

    const int port = open(argv[1], O_RDONLY | O_NOCTTY | O_NONBLOCK);
    if (port == -1) {
        std::cerr << "Could not open " << argv[1] << ": " << std::strerror(errno) << '\n';
        return 1;
    }
    if (!configure_serial(port) || fcntl(port, F_SETFL, 0) == -1) {
        std::cerr << "Could not configure serial port: " << std::strerror(errno) << '\n';
        close(port);
        return 1;
    }

    std::string line;
    // Discard a partial first row if the Arduino was already transmitting.
    bool discard_line = true;
    char buffer[256];
    for (;;) {
        const auto count = read(port, buffer, sizeof(buffer));
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) {
            if (count < 0) {
                std::cerr << "Serial read failed: " << std::strerror(errno) << '\n';
            }
            close(port);
            return count < 0 ? 1 : 0;
        }
        for (std::size_t i = 0; i < static_cast<std::size_t>(count); ++i) {
            if (buffer[i] == '\n') {
                if (!discard_line) print_sample(line);
                line.clear();
                discard_line = false;
            } else if (!discard_line) {
                if (line.size() < 256) {
                    line += buffer[i];
                } else {
                    discard_line = true;
                }
            }
        }
    }
}
