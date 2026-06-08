// TCP файловый клиент к серверу. Скачивает файл и сохраняет к себе.
// Два режима: интерактивный (команды GET в цикле) и одиночный запрос из аргументов.
// Кроссплатформенный - сетевые заголовки разведены через ifdef, как в сервере.

#ifdef _WIN32
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #pragma comment(lib, "ws2_32.lib")
    typedef int socklen_t;
#else
    // те же подмены винсоковских имён, что и в сервере
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <unistd.h>
    #define SOCKET         int
    #define INVALID_SOCKET (-1)
    #define SOCKET_ERROR   (-1)
    #define closesocket    close
#endif

#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <cstring>
#include <cstdint>

static const size_t CHUNK_SIZE = 65536;

static std::string trim(const std::string& s) {
    const char* ws = " \t\r\n";
    size_t start = s.find_first_not_of(ws);
    if (start == std::string::npos) return "";
    size_t end = s.find_last_not_of(ws);
    return s.substr(start, end - start + 1);
}

// читаем одну строку ответа (до \n) - это всегда строка вида "200 <размер>"
// или код ошибки. Дальше за ней могут идти бинарные данные файла, их уже не трогаем
static std::string recvLine(SOCKET sock) {
    std::string line;
    char c = 0;
    while (line.size() < 4096) {
        int n = recv(sock, &c, 1, 0);
        if (n <= 0) break;
        if (c == '\n') break;
        if (c != '\r') line += c;
    }
    return line;
}

static SOCKET connectToServer(const std::string& ip, int port) {
    SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET) return INVALID_SOCKET;

    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port   = htons(static_cast<uint16_t>(port));
    if (inet_pton(AF_INET, ip.c_str(), &serverAddr.sin_addr) != 1) {
        closesocket(sock);
        return INVALID_SOCKET;
    }

    if (connect(sock, reinterpret_cast<sockaddr*>(&serverAddr), sizeof(serverAddr)) == SOCKET_ERROR) {
        closesocket(sock);
        return INVALID_SOCKET;
    }
    return sock;
}

// из пути "docs/manual.pdf" достаём "manual.pdf" - под этим именем и сохраним,
// если пользователь не задал своё
static std::string baseName(const std::string& path) {
    size_t pos = path.find_last_of("/\\");
    if (pos == std::string::npos) return path;
    return path.substr(pos + 1);
}

static bool downloadFile(const std::string& serverIP, int port,
                          const std::string& remotePath, const std::string& savePath) {
    SOCKET sock = connectToServer(serverIP, port);
    if (sock == INVALID_SOCKET) {
        std::cerr << "[ERROR] Cannot connect to " << serverIP << ":" << port << "\n";
        return false;
    }

    std::string request = "GET " + remotePath + "\r\n";
    int sent = static_cast<int>(send(sock, request.c_str(),
                                      static_cast<int>(request.size()), 0));
    if (sent == SOCKET_ERROR) {
        std::cerr << "[ERROR] Failed to send request\n";
        closesocket(sock);
        return false;
    }

    // первая строка ответа решает всё: не "200" - значит ошибка, дальше не читаем
    std::string response = recvLine(sock);
    response = trim(response);

    if (response.substr(0, 3) != "200") {
        std::cerr << "[ERROR] Server: " << response << "\n";
        closesocket(sock);
        return false;
    }

    // вытаскиваем размер из "200 <size>"
    long long fileSize = 0;
    if (response.size() > 4) {
        try { fileSize = std::stoll(response.substr(4)); }
        catch (...) { fileSize = -1; }
    }

    std::string actualSavePath = savePath.empty() ? baseName(remotePath) : savePath;
    if (actualSavePath.empty()) actualSavePath = "downloaded_file";

    std::ofstream outFile(actualSavePath, std::ios::binary);
    if (!outFile.is_open()) {
        std::cerr << "[ERROR] Cannot create file: " << actualSavePath << "\n";
        closesocket(sock);
        return false;
    }

    std::vector<char> buf(CHUNK_SIZE);
    long long totalReceived = 0;
    bool success = true;

    if (fileSize > 0) {
        // размер знаем - читаем ровно столько байт и не ждём лишнего
        long long remaining = fileSize;
        while (remaining > 0) {
            size_t toRead = static_cast<size_t>(
                std::min(static_cast<long long>(CHUNK_SIZE), remaining));
            int n = static_cast<int>(recv(sock, buf.data(), static_cast<int>(toRead), 0));
            if (n <= 0) { success = false; break; }
            outFile.write(buf.data(), n);
            totalReceived += n;
            remaining     -= n;
        }
    } else {
        // размер нулевой/неизвестный - читаем, пока сервер не закроет соединение
        while (true) {
            int n = static_cast<int>(recv(sock, buf.data(),
                                           static_cast<int>(buf.size()), 0));
            if (n <= 0) break;
            outFile.write(buf.data(), n);
            totalReceived += n;
        }
    }

    outFile.close();
    closesocket(sock);

    if (success) {
        std::cout << "[OK] Saved: " << actualSavePath
                  << " (" << totalReceived << " bytes)\n";
    } else {
        std::cerr << "[WARN] Transfer incomplete: received " << totalReceived
                  << " of " << fileSize << " bytes\n";
    }
    return success;
}

static void printHelp() {
    std::cout << "Commands:\n";
    std::cout << "  GET <remote_path>            download file, save as <filename>\n";
    std::cout << "  GET <remote_path> <save_as>  download and save as <save_as>\n";
    std::cout << "  quit / exit                  exit\n";
    std::cout << "  help                         show this message\n\n";
}

int main(int argc, char* argv[]) {
    if (argc < 3) {
        std::cerr << "TCP File Client\n\n";
        std::cerr << "Usage:\n";
        std::cerr << "  " << argv[0] << " <server_ip> <port>                    (interactive)\n";
        std::cerr << "  " << argv[0] << " <server_ip> <port> <remote_path>      (single request)\n";
        std::cerr << "  " << argv[0] << " <server_ip> <port> <remote_path> <save_as>\n";
        return 1;
    }

    std::string serverIP = argv[1];
    int port = std::stoi(argv[2]);

#ifdef _WIN32
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        std::cerr << "[ERROR] WSAStartup failed\n";
        return 1;
    }
#endif

    int exitCode = 0;

    if (argc >= 4) {
        // путь к файлу пришёл аргументом - качаем один раз и выходим
        std::string remotePath = argv[3];
        std::string savePath   = (argc >= 5) ? argv[4] : "";
        if (!downloadFile(serverIP, port, remotePath, savePath))
            exitCode = 1;
    } else {
        // аргументов нет - крутим цикл и принимаем команды GET от пользователя
        std::cout << "=== TCP File Client ===\n";
        std::cout << "Server: " << serverIP << ":" << port << "\n";
        printHelp();

        std::string input;
        while (true) {
            std::cout << "> ";
            if (!std::getline(std::cin, input)) break;
            input = trim(input);
            if (input.empty()) continue;

            if (input == "quit" || input == "exit" || input == "q") break;
            if (input == "help") { printHelp(); continue; }

            // разбираем команду "GET <путь> [имя_для_сохранения]"
            if (input.size() >= 4 && input.substr(0, 4) == "GET ") {
                std::string rest = trim(input.substr(4));
                std::string remotePath, savePath;

                // делим по первому пробелу: до него путь, после - имя сохранения
                size_t sp = rest.find(' ');
                if (sp == std::string::npos) {
                    remotePath = rest;
                    savePath   = "";
                } else {
                    remotePath = rest.substr(0, sp);
                    savePath   = trim(rest.substr(sp + 1));
                }

                if (remotePath.empty()) {
                    std::cerr << "[ERROR] Empty path\n";
                    continue;
                }

                downloadFile(serverIP, port, remotePath, savePath);
            } else {
                std::cerr << "[ERROR] Unknown command. Type 'help' for usage.\n";
            }
        }
    }

#ifdef _WIN32
    WSACleanup();
#endif
    return exitCode;
}
