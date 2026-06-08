// UDP DNS-сервер. Принимает доменное имя, ищет его в текстовом файле
// и отвечает "OK <ip>" либо "ERROR NOT_FOUND". Работает и под Linux, и под Windows,
// поэтому сетевые заголовки и пара типов разведены через ifdef ниже.

#ifdef _WIN32
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #pragma comment(lib, "ws2_32.lib")
    typedef int socklen_t;
#else
    // на Linux подменяем винсоковские имена своими, чтобы код дальше был общим
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <unistd.h>
    #define SOCKET int
    #define INVALID_SOCKET (-1)
    #define SOCKET_ERROR   (-1)
    #define closesocket    close
#endif

#include <iostream>
#include <fstream>
#include <map>
#include <string>
#include <cstring>
#include <csignal>
#include <cstdint>

static const int    DNS_PORT    = 5300;
static const int    BUF_SIZE    = 512;
static volatile bool g_running = true;

// по Ctrl+C просто роняем флаг, чтобы выйти из цикла и закрыть сокет
void signalHandler(int) { g_running = false; }

// обрезаем пробелы и переводы строк по краям - и в строках файла, и в запросе
static std::string trim(const std::string& s) {
    const char* ws = " \t\r\n";
    size_t start = s.find_first_not_of(ws);
    if (start == std::string::npos) return "";
    size_t end = s.find_last_not_of(ws);
    return s.substr(start, end - start + 1);
}

// Читаем файл записей целиком в map: ключ - домен, значение - ip.
// Формат строки "домен=ip", пустые строки и комментарии с # пропускаем.
static std::map<std::string, std::string> loadRecords(const std::string& path) {
    std::map<std::string, std::string> records;
    std::ifstream file(path);
    if (!file.is_open()) {
        std::cerr << "[WARN] Cannot open records file: " << path << "\n";
        return records;
    }
    std::string line;
    while (std::getline(file, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        size_t pos = line.find('=');
        if (pos == std::string::npos) continue;  
        std::string domain = trim(line.substr(0, pos));
        std::string ip     = trim(line.substr(pos + 1));
        if (!domain.empty() && !ip.empty())
            records[domain] = ip;
    }
    std::cout << "[INFO] Loaded " << records.size() << " record(s) from " << path << "\n";
    return records;
}

int main(int argc, char* argv[]) {
    std::string recordsFile = "dns_records.txt";
    int port = DNS_PORT;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--port" && i + 1 < argc) {
            port = std::stoi(argv[++i]);
        } else if (arg == "--help") {
            std::cout << "Usage: " << argv[0] << " [records_file] [--port N]\n";
            return 0;
        } else {
            recordsFile = arg;
        }
    }

    signal(SIGINT,  signalHandler);
    signal(SIGTERM, signalHandler);

#ifdef _WIN32
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        std::cerr << "[ERROR] WSAStartup failed\n";
        return 1;
    }
#endif

    SOCKET sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock == INVALID_SOCKET) {
        std::cerr << "[ERROR] socket() failed\n";
        return 1;
    }

    // без SO_REUSEADDR после рестарта порт может ещё висеть занятым
    int reuse = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    sockaddr_in serverAddr{};
    serverAddr.sin_family      = AF_INET;
    serverAddr.sin_addr.s_addr = INADDR_ANY;
    serverAddr.sin_port        = htons(static_cast<uint16_t>(port));

    if (bind(sock, reinterpret_cast<sockaddr*>(&serverAddr), sizeof(serverAddr)) == SOCKET_ERROR) {
        std::cerr << "[ERROR] bind() failed on port " << port << "\n";
        closesocket(sock);
        return 1;
    }

    std::cout << "=== UDP DNS Server ===\n";
    std::cout << "Port        : " << port << "\n";
    std::cout << "Records file: " << recordsFile << "\n";
    std::cout << "Press Ctrl+C to stop.\n\n";

    char buffer[BUF_SIZE];
    sockaddr_in clientAddr{};
    socklen_t   clientLen = sizeof(clientAddr);

    while (g_running) {
        // перечитываем файл на каждой итерации - так правки записей подхватываются
        // на лету, без перезапуска сервера
        auto records = loadRecords(recordsFile);

        memset(buffer, 0, BUF_SIZE);
        int received = static_cast<int>(
            recvfrom(sock, buffer, BUF_SIZE - 1, 0,
                     reinterpret_cast<sockaddr*>(&clientAddr), &clientLen));

        if (received <= 0) {
            if (!g_running) break;
            continue;
        }

        std::string domain(buffer, static_cast<size_t>(received));
        domain = trim(domain);

        char clientIP[INET_ADDRSTRLEN] = {};
        inet_ntop(AF_INET, &clientAddr.sin_addr, clientIP, INET_ADDRSTRLEN);

        std::cout << "[QUERY] " << clientIP << ":" << ntohs(clientAddr.sin_port)
                  << " asked for \"" << domain << "\"\n";

        // нашли домен - отдаём ip, нет - говорим что не нашли
        std::string response;
        auto it = records.find(domain);
        if (it != records.end()) {
            response = "OK " + it->second;
        } else {
            response = "ERROR NOT_FOUND";
        }
        std::cout << "[REPLY] " << response << "\n";

        sendto(sock, response.c_str(), static_cast<int>(response.size()), 0,
               reinterpret_cast<const sockaddr*>(&clientAddr), clientLen);
    }

    std::cout << "\n[INFO] Server shutting down...\n";
    closesocket(sock);

#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}
