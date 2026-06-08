// TCP файловый сервер. Принимает строку "GET <путь>", отдаёт строку
// "200 <размер>" и следом сами байты файла, либо код ошибки. Файлы раздаются
// только из заданной корневой папки. Кроссплатформенный - сетевые заголовки
// разведены через ifdef, как и в прошлой лабе.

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
    #define SOCKET     int
    #define INVALID_SOCKET (-1)
    #define SOCKET_ERROR   (-1)
    #define closesocket    close
#endif

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <cstring>
#include <csignal>
#include <cstdint>
#include <sys/stat.h>

static const int    DEFAULT_PORT  = 8080;
static const size_t CHUNK_SIZE    = 65536;   // файл шлём кусками по 64 КБ, не целиком
static volatile bool g_running   = true;

// по Ctrl+C роняем флаг и выходим из accept-цикла
void signalHandler(int) { g_running = false; }

static std::string trim(const std::string& s) {
    const char* ws = " \t\r\n";
    size_t start = s.find_first_not_of(ws);
    if (start == std::string::npos) return "";
    size_t end = s.find_last_not_of(ws);
    return s.substr(start, end - start + 1);
}

// send() за один вызов может отправить не всё, поэтому крутим, пока не уйдут все байты
static void sendAll(SOCKET sock, const char* data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        int n = static_cast<int>(
            send(sock, data + sent, static_cast<int>(len - sent), 0));
        if (n <= 0) break;
        sent += static_cast<size_t>(n);
    }
}

static void sendLine(SOCKET sock, const std::string& line) {
    std::string msg = line + "\r\n";
    sendAll(sock, msg.c_str(), msg.size());
}

// Не даём клиенту вылезти за корневую папку. Без этого "GET ../../etc/passwd"
// увёл бы сервер по всей файловой системе. Надёжно: запрещаем ".."
// в пути и абсолютные пути (начинающиеся с / или \).
static bool isPathSafe(const std::string& requestedPath) {
    if (requestedPath.find("..") != std::string::npos) return false;
    if (!requestedPath.empty() && (requestedPath[0] == '/' || requestedPath[0] == '\\'))
        return false;
    return true;
}

static void handleClient(SOCKET clientSock, const std::string& rootDir,
                          const std::string& clientIP) {
    // читаем запрос побайтно до перевода строки. Лимит в 4096 - чтобы кто-нибудь
    // не завалил нас бесконечной строкой без \n
    std::string request;
    char c = 0;
    while (request.size() < 4096) {
        int n = recv(clientSock, &c, 1, 0);
        if (n <= 0) break;
        if (c == '\n') break;
        if (c != '\r') request += c;
    }

    request = trim(request);
    std::cout << "[" << clientIP << "] Request: " << request << "\n";

    if (request.size() < 4 || request.substr(0, 4) != "GET ") {
        sendLine(clientSock, "400 Bad request");
        std::cout << "[" << clientIP << "] 400 Bad request\n";
        return;
    }

    std::string filePath = trim(request.substr(4));

    if (!isPathSafe(filePath)) {
        sendLine(clientSock, "403 Access denied");
        std::cout << "[" << clientIP << "] 403 Access denied: " << filePath << "\n";
        return;
    }

    std::string fullPath = rootDir;
    if (fullPath.back() != '/' && fullPath.back() != '\\')
        fullPath += '/';
    fullPath += filePath;

    std::ifstream file(fullPath, std::ios::binary);
    if (!file.is_open()) {
        sendLine(clientSock, "404 File not found");
        std::cout << "[" << clientIP << "] 404 Not found: " << fullPath << "\n";
        return;
    }

    // узнаём размер файла: прыгаем в конец, смотрим позицию, возвращаемся в начало.
    // размер нужен заранее, чтобы клиент знал, сколько байт ему ждать
    file.seekg(0, std::ios::end);
    std::streamsize fileSize = file.tellg();
    file.seekg(0, std::ios::beg);

    if (fileSize < 0) {
        sendLine(clientSock, "500 Cannot read file");
        return;
    }

    // сперва строка "200 <размер>", потом сам файл кусками
    std::string header = "200 " + std::to_string(fileSize);
    sendLine(clientSock, header);

    std::vector<char> buf(CHUNK_SIZE);
    size_t totalSent = 0;
    while (file) {
        file.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        std::streamsize n = file.gcount();
        if (n <= 0) break;
        sendAll(clientSock, buf.data(), static_cast<size_t>(n));
        totalSent += static_cast<size_t>(n);
    }

    std::cout << "[" << clientIP << "] 200 OK: " << fullPath
              << " (" << totalSent << " bytes)\n";
}

int main(int argc, char* argv[]) {
    int port = DEFAULT_PORT;
    std::string rootDir = ".";

    if (argc >= 2) port    = std::stoi(argv[1]);
    if (argc >= 3) rootDir = argv[2];

    signal(SIGINT,  signalHandler);
    signal(SIGTERM, signalHandler);

#ifdef _WIN32
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        std::cerr << "[ERROR] WSAStartup failed\n";
        return 1;
    }
#endif

    SOCKET listenSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listenSock == INVALID_SOCKET) {
        std::cerr << "[ERROR] socket() failed\n";
        return 1;
    }

    int reuse = 1;
    setsockopt(listenSock, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    sockaddr_in addr{};
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port        = htons(static_cast<uint16_t>(port));

    if (bind(listenSock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        std::cerr << "[ERROR] bind() failed on port " << port << "\n";
        closesocket(listenSock);
        return 1;
    }

    if (listen(listenSock, 10) == SOCKET_ERROR) {
        std::cerr << "[ERROR] listen() failed\n";
        closesocket(listenSock);
        return 1;
    }

    std::cout << "=== TCP File Server ===\n";
    std::cout << "Port    : " << port << "\n";
    std::cout << "Root dir: " << rootDir << "\n";
    std::cout << "Press Ctrl+C to stop.\n\n";

    while (g_running) {
        sockaddr_in clientAddr{};
        socklen_t   clientLen = sizeof(clientAddr);

        SOCKET clientSock = accept(listenSock,
                                   reinterpret_cast<sockaddr*>(&clientAddr), &clientLen);
        if (clientSock == INVALID_SOCKET) {
            if (!g_running) break;
            continue;
        }

        char clientIP[INET_ADDRSTRLEN] = {};
        inet_ntop(AF_INET, &clientAddr.sin_addr, clientIP, INET_ADDRSTRLEN);
        std::cout << "[CONNECT] " << clientIP << ":" << ntohs(clientAddr.sin_port) << "\n";

        handleClient(clientSock, rootDir, clientIP);

        closesocket(clientSock);
        std::cout << "[DISCONNECT] " << clientIP << "\n";
    }

    std::cout << "\n[INFO] Server shutting down...\n";
    closesocket(listenSock);

#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}
