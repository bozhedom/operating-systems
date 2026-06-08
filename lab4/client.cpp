// UDP DNS-клиент к серверу. Умеет два режима: интерактивный (спрашивает
// домены в цикле) и одиночный запрос из аргументов. Кроссплатформенный - сетевые
// заголовки разведены через ifdef, как и в сервере.

#ifdef _WIN32
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #pragma comment(lib, "ws2_32.lib")
    typedef int socklen_t;
#else
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <unistd.h>
    #include <sys/time.h>
    // те же подмены винсоковских имён, что и в сервере
    #define SOCKET int
    #define INVALID_SOCKET (-1)
    #define SOCKET_ERROR   (-1)
    #define closesocket    close
#endif

#include <iostream>
#include <string>
#include <cstring>
#include <cstdint>

static const int DNS_PORT    = 5300;
static const int BUF_SIZE    = 512;
static const int TIMEOUT_SEC = 5;

static std::string trim(const std::string& s) {
    const char* ws = " \t\r\n";
    size_t start = s.find_first_not_of(ws);
    if (start == std::string::npos) return "";
    size_t end = s.find_last_not_of(ws);
    return s.substr(start, end - start + 1);
}

// UDP-ответ может не прийти вообще (сервер не запущен, пакет потерялся),
// поэтому вешаем таймаут на recvfrom, иначе клиент завис бы навсегда.
// На Windows таймаут задаётся как DWORD в мс, на Linux - через struct timeval.
static bool setRecvTimeout(SOCKET sock, int seconds) {
#ifdef _WIN32
    DWORD timeout = static_cast<DWORD>(seconds) * 1000;
    return setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO,
                      reinterpret_cast<const char*>(&timeout), sizeof(timeout)) == 0;
#else
    struct timeval tv{};
    tv.tv_sec  = seconds;
    tv.tv_usec = 0;
    return setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO,
                      reinterpret_cast<const char*>(&tv), sizeof(tv)) == 0;
#endif
}

// Один цикл "отправил домен - получил ответ". Возвращаем сырую строку ответа
// сервера, а её разбором ("OK ..." / "ERROR ...") занимается уже вызывающий код.
static std::string queryDNS(SOCKET sock, const sockaddr_in& serverAddr,
                             const std::string& domain) {
    int sent = static_cast<int>(
        sendto(sock, domain.c_str(), static_cast<int>(domain.size()), 0,
               reinterpret_cast<const sockaddr*>(&serverAddr), sizeof(serverAddr)));
    if (sent == SOCKET_ERROR) {
        return "ERROR SEND_FAILED";
    }

    char buffer[BUF_SIZE] = {};
    sockaddr_in from{};
    socklen_t   fromLen = sizeof(from);
    int received = static_cast<int>(
        recvfrom(sock, buffer, BUF_SIZE - 1, 0,
                 reinterpret_cast<sockaddr*>(&from), &fromLen));

    // <=0 тут значит сработал таймаут из setRecvTimeout - ответа так и не дождались
    if (received <= 0) {
        return "ERROR TIMEOUT";
    }

    return std::string(buffer, static_cast<size_t>(received));
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "UDP DNS Client\n\n";
        std::cerr << "Usage:\n";
        std::cerr << "  " << argv[0] << " <server_ip> [--port N] [domain]\n\n";
        std::cerr << "Examples:\n";
        std::cerr << "  " << argv[0] << " 127.0.0.1              (interactive)\n";
        std::cerr << "  " << argv[0] << " 127.0.0.1 yandex.ru    (single query)\n";
        std::cerr << "  " << argv[0] << " 127.0.0.1 --port 5300 yandex.ru\n";
        return 1;
    }

    std::string serverIP = argv[1];
    int port = DNS_PORT;
    std::string singleQuery;

    for (int i = 2; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--port" && i + 1 < argc) {
            port = std::stoi(argv[++i]);
        } else {
            singleQuery = arg;
        }
    }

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

    setRecvTimeout(sock, TIMEOUT_SEC);

    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port   = htons(static_cast<uint16_t>(port));

    if (inet_pton(AF_INET, serverIP.c_str(), &serverAddr.sin_addr) != 1) {
        std::cerr << "[ERROR] Invalid server IP: " << serverIP << "\n";
        closesocket(sock);
        return 1;
    }

    int exitCode = 0;

    if (!singleQuery.empty()) {
        // домен пришёл аргументом - спросили один раз, напечатали ответ и вышли.
        // ненулевой код возврата на неуспех удобен для скриптов
        std::string response = queryDNS(sock, serverAddr, singleQuery);
        std::cout << singleQuery << " -> " << response << "\n";
        if (response.substr(0, 2) != "OK") exitCode = 1;
    } else {
        // домена в аргументах нет - крутим цикл и спрашиваем у пользователя
        std::cout << "=== UDP DNS Client ===\n";
        std::cout << "Server: " << serverIP << ":" << port << "\n";
        std::cout << "Type domain name and press Enter. Type 'quit' to exit.\n\n";

        std::string input;
        while (true) {
            std::cout << "> ";
            if (!std::getline(std::cin, input)) break;
            input = trim(input);
            if (input.empty()) continue;
            if (input == "quit" || input == "exit" || input == "q") break;

            std::string response = queryDNS(sock, serverAddr, input);

            if (response.substr(0, 2) == "OK") {
                std::string ip = response.substr(3);
                std::cout << "[FOUND] " << input << " = " << ip << "\n";
            } else if (response == "ERROR NOT_FOUND") {
                std::cout << "[NOT FOUND] No record for \"" << input << "\"\n";
            } else if (response == "ERROR TIMEOUT") {
                std::cout << "[TIMEOUT] No response from server (waited " << TIMEOUT_SEC << "s)\n";
            } else {
                std::cout << "[ERROR] " << response << "\n";
            }
        }
    }

    closesocket(sock);
#ifdef _WIN32
    WSACleanup();
#endif
    return exitCode;
}
