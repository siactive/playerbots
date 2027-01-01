//These methods are supposed to be called asynchronous from the main processes 'and' be greatly delayed by LLM interfernece.
//As such performance (such as opting to use regex) was not a consideration.
//And yes I used chat-gpt to write most of this. LLM for LLM code is what I call fitting.

#include "PlayerbotLLMInterface.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <iostream>
#include <mutex>
#include <openssl/ssl.h>
#include <openssl/err.h>
#include <random>
#include <regex>
#include <sstream>
#include <string>
#include <cstring>
#include <thread>
#include <unordered_map>
#include "Log/Log.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotTextMgr.h"
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <netinet/in.h>
#include <cstring>
#include <fcntl.h>
#include <errno.h>
#include <netdb.h>
#endif


namespace
{
#ifdef _WIN32
    struct WinsockInitializer
    {
        bool initialized = false;

        WinsockInitializer()
        {
            WSADATA wsaData;
            initialized = (WSAStartup(MAKEWORD(2, 2), &wsaData) == 0);
            if (!initialized)
                sLog.outError("BotLLM: WSAStartup failed");
        }

        ~WinsockInitializer()
        {
            if (initialized)
                WSACleanup();
        }
    };

    bool EnsureWinsockInitialized()
    {
        static WinsockInitializer s_winsockInit;
        return s_winsockInit.initialized;
    }
#endif

    // Win-1251 to Unicode codepoint table for bytes 0x80-0xFF
    static const uint32_t win1251_to_unicode[128] = {
        0x0402,
        0x0403,
        0x201A,
        0x0453,
        0x201E,
        0x2026,
        0x2020,
        0x2021,
        0x20AC,
        0x2030,
        0x0409,
        0x2039,
        0x040A,
        0x040C,
        0x040B,
        0x040F,
        0x0452,
        0x2018,
        0x2019,
        0x201C,
        0x201D,
        0x2022,
        0x2013,
        0x2014,
        0x0000,
        0x2122,
        0x0459,
        0x203A,
        0x045A,
        0x045C,
        0x045B,
        0x045F,
        0x00A0,
        0x040E,
        0x045E,
        0x0408,
        0x00A4,
        0x0490,
        0x00A6,
        0x00A7,
        0x0401,
        0x00A9,
        0x0404,
        0x00AB,
        0x00AC,
        0x00AD,
        0x00AE,
        0x0407,
        0x00B0,
        0x00B1,
        0x0406,
        0x0456,
        0x0491,
        0x00B5,
        0x00B6,
        0x00B7,
        0x0451,
        0x2116,
        0x0454,
        0x00BB,
        0x0458,
        0x0405,
        0x0455,
        0x0457,
        0x0410,
        0x0411,
        0x0412,
        0x0413,
        0x0414,
        0x0415,
        0x0416,
        0x0417,
        0x0418,
        0x0419,
        0x041A,
        0x041B,
        0x041C,
        0x041D,
        0x041E,
        0x041F,
        0x0420,
        0x0421,
        0x0422,
        0x0423,
        0x0424,
        0x0425,
        0x0426,
        0x0427,
        0x0428,
        0x0429,
        0x042A,
        0x042B,
        0x042C,
        0x042D,
        0x042E,
        0x042F,
        0x0430,
        0x0431,
        0x0432,
        0x0433,
        0x0434,
        0x0435,
        0x0436,
        0x0437,
        0x0438,
        0x0439,
        0x043A,
        0x043B,
        0x043C,
        0x043D,
        0x043E,
        0x043F,
        0x0440,
        0x0441,
        0x0442,
        0x0443,
        0x0444,
        0x0445,
        0x0446,
        0x0447,
        0x0448,
        0x0449,
        0x044A,
        0x044B,
        0x044C,
        0x044D,
        0x044E,
        0x044F,
    };

    static void AppendUtf8(std::string& out, uint32_t cp)
    {
        if (cp < 0x80) {
            out += (char)cp;
        }
        else if (cp < 0x800) {
            out += (char)(0xC0 | (cp >> 6));
            out += (char)(0x80 | (cp & 0x3F));
        }
        else {
            out += (char)(0xE0 | (cp >> 12));
            out += (char)(0x80 | ((cp >> 6) & 0x3F));
            out += (char)(0x80 | (cp & 0x3F));
        }
    }

    static bool IsValidUtf8(const std::string& s)
    {
        size_t i = 0;
        while (i < s.size()) {
            unsigned char c = (unsigned char)s[i];
            int bytes;
            if (c < 0x80) {
                i++;
                continue;
            }
            else if ((c & 0xE0) == 0xC0)
                bytes = 2;
            else if ((c & 0xF0) == 0xE0)
                bytes = 3;
            else if ((c & 0xF8) == 0xF0)
                bytes = 4;
            else
                return false;
            for (int j = 1; j < bytes; j++)
                if (i + j >= s.size() || ((unsigned char)s[i + j] & 0xC0) != 0x80)
                    return false;
            i += bytes;
        }
        return true;
    }

    static std::string Win1251ToUtf8(const std::string& input)
    {
        std::string result;
        result.reserve(input.size() * 2);
        for (unsigned char c : input) {
            if (c < 0x80)
                result += (char)c;
            else {
                uint32_t cp = win1251_to_unicode[c - 0x80];
                if (cp)
                    AppendUtf8(result, cp);
            }
        }
        return result;
    }

} // namespace

std::string PlayerbotLLMInterface::SanitizeForJson(const std::string& input)
{
    // If input is not valid UTF-8, assume Win-1251 (WoW 1.12.1 client encoding)
    bool inputIsUtf8 = IsValidUtf8(input);
    const std::string src = inputIsUtf8 ? input : Win1251ToUtf8(input);

    std::string sanitized;
    sanitized.reserve(src.size());
    for (size_t i = 0; i < src.size(); i++) {
        unsigned char c = (unsigned char)src[i];
        switch (c) {
            case '\"': sanitized += "\\\""; break;
            case '\\': sanitized += "\\\\"; break;
            case '\b': sanitized += "\\b"; break;
            case '\f': sanitized += "\\f"; break;
            case '\n': sanitized += "\\n"; break;
            case '\r': sanitized += "\\r"; break;
            case '\t': sanitized += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buffer[7];
                    snprintf(buffer, sizeof(buffer), "\\u%04x", c);
                    sanitized += buffer;
                }
                else {
                    sanitized += (char)c;
                }
        }
    }
    return sanitized;
}

inline void SetNonBlockingSocket(int sock) {
#ifdef _WIN32
    u_long mode = 1;
    if (ioctlsocket(sock, FIONBIO, &mode) != 0) {
        sLog.outError("BotLLM: Failed to set non-blocking mode on socket. Error: %d", WSAGetLastError());
    }
#else
    int flags = fcntl(sock, F_GETFL, 0);
    if (flags == -1 || fcntl(sock, F_SETFL, flags | O_NONBLOCK) == -1) {
        sLog.outError("BotLLM: Failed to set non-blocking mode on socket. Error: %s", strerror(errno));
    }
#endif
}

inline void RestoreBlockingSocket(int sock) {
#ifdef _WIN32
    u_long mode = 0;
    ioctlsocket(sock, FIONBIO, &mode);
#else
    int flags = fcntl(sock, F_GETFL, 0);
    if (flags != -1) {
        fcntl(sock, F_SETFL, flags & ~O_NONBLOCK);
    }
#endif
}

inline std::string SSLRecvWithTimeout(SSL* ssl, int timeout_seconds, int& bytesRead) {
    char buffer[4096];
    std::string response;
    
    auto start = std::chrono::steady_clock::now();
    
    while (true) {
        bytesRead = SSL_read(ssl, buffer, sizeof(buffer) - 1);
        
        if (bytesRead > 0) {
            buffer[bytesRead] = '\0';
            response += buffer;
        }
        else {
            int ssl_error = SSL_get_error(ssl, bytesRead);
            if (ssl_error == SSL_ERROR_WANT_READ || ssl_error == SSL_ERROR_WANT_WRITE) {
                auto now = std::chrono::steady_clock::now();
                if (std::chrono::duration_cast<std::chrono::seconds>(now - start).count() >= timeout_seconds) {
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
            else {
                break;
            }
        }
    }
    
    return response;
}

inline std::string RecvWithTimeout(int sock, int timeout_seconds, int& bytesRead) {
    char buffer[4096];
    int bufferSize = sizeof(buffer);
    std::string response;

    SetNonBlockingSocket(sock);

    auto start = std::chrono::steady_clock::now();

    while (true) {
        bytesRead = recv(sock, buffer, bufferSize - 1, 0);

        if (bytesRead > 0) {
            buffer[bytesRead] = '\0';
            response += buffer;
        }
        else if (bytesRead == -1) {
#ifdef _WIN32
            if (WSAGetLastError() == WSAEWOULDBLOCK) {
#else
            if (errno == EWOULDBLOCK || errno == EAGAIN) {
#endif
                auto now = std::chrono::steady_clock::now();
                if (std::chrono::duration_cast<std::chrono::seconds>(now - start).count() >= timeout_seconds) {
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
            else {
#ifdef _WIN32
                sLog.outError("BotLLM: recv error: %d", WSAGetLastError());
#else
                sLog.outError("BotLLM: recv error: %s", strerror(errno));
#endif
                break;
            }
            }
        else {
            break;
        }
        }

    RestoreBlockingSocket(sock);

    return response;
    }

std::string GetSSLError() {
    unsigned long err = ERR_get_error();
    char err_buf[256];
    ERR_error_string_n(err, err_buf, sizeof(err_buf));
    return std::string(err_buf);
}

std::string PlayerbotLLMInterface::Generate(const std::string& prompt, int timeOutSeconds, int maxGenerations, std::vector<std::string> & debugLines) {
    bool debug = !debugLines.empty();

    if (sPlayerbotLLMInterface.generationCount > maxGenerations)
    {
        if (debug)
            debugLines.push_back("Maximum generations reached " + std::to_string(sPlayerbotLLMInterface.generationCount) + "/" + std::to_string(maxGenerations));
        return {};
    }

    sPlayerbotLLMInterface.generationCount++;

    if (debug)
        debugLines.push_back("Generations start " + std::to_string(sPlayerbotLLMInterface.generationCount) + "/" + std::to_string(maxGenerations));

#ifdef _WIN32
    if (!EnsureWinsockInitialized()) {
        if (debug)
            debugLines.push_back("WSAStartup failed");

        sPlayerbotLLMInterface.generationCount--;
        return "error";
    }
#endif

    ParsedUrl parsedUrl = sPlayerbotAIConfig.llmEndPointUrl;

    if (debug)
        debugLines.push_back("Resolve hostname to IP address: " + parsedUrl.hostname + " " + std::to_string(parsedUrl.port));

    struct addrinfo hints = {}, * res;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    
    std::string portStr = std::to_string(parsedUrl.port);
    if (getaddrinfo(parsedUrl.hostname.c_str(), portStr.c_str(), &hints, &res) != 0) {
        if (debug)
            debugLines.push_back("Failed to resolve hostname: " + parsedUrl.hostname);

        sLog.outError("BotLLM: Failed to resolve hostname: %s", parsedUrl.hostname.c_str());
        sPlayerbotLLMInterface.generationCount--;
        return "error";
    }

    if (debug)
        debugLines.push_back("Create a socket");
    
    int sock = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    
#ifdef _WIN32
    if (sock == INVALID_SOCKET) {
        if (debug)
            debugLines.push_back("Socket creation failed");

        sLog.outError("BotLLM: Socket creation failed. Error: %d", WSAGetLastError());
        freeaddrinfo(res);
        sPlayerbotLLMInterface.generationCount--;
        return "error";
    }
#else
    if (sock < 0) {
        if (debug)
            debugLines.push_back("Socket creation failed");

        sLog.outError("BotLLM: Socket creation failed. Error: %s", strerror(errno));
        freeaddrinfo(res);
        sPlayerbotLLMInterface.generationCount--;
        return "error";
    }
#endif

    if (debug)
        debugLines.push_back("Connect to the server");

    if (connect(sock, res->ai_addr, res->ai_addrlen) < 0) {
        if (debug)
            debugLines.push_back("Connection to server failed");

#ifdef _WIN32
        sLog.outError("BotLLM: Connection to server failed. Error: %d", WSAGetLastError());
        closesocket(sock);
#else
        sLog.outError("BotLLM: Connection to server failed. Error: %s", strerror(errno));
        close(sock);
#endif
        freeaddrinfo(res);
        sPlayerbotLLMInterface.generationCount--;
        return "error";
    }

    freeaddrinfo(res);

    SSL_CTX* ctx = nullptr;
    SSL* ssl = nullptr;
    std::string response;

    if (parsedUrl.https)
    {
        static std::once_flag sslInitFlag;
        std::call_once(sslInitFlag, []() {
            SSL_library_init();
            SSL_load_error_strings();
            OpenSSL_add_all_algorithms();
        });

        const SSL_METHOD* method = TLS_client_method();
        ctx = SSL_CTX_new(method);
        if (!ctx) {
            if (debug)
                debugLines.push_back("Failed to create SSL context: " + GetSSLError());
            sLog.outError("BotLLM: Failed to create SSL context: %s", GetSSLError().c_str());
#ifdef _WIN32
            closesocket(sock);
#else
            close(sock);
#endif
            sPlayerbotLLMInterface.generationCount--;
            return "error";
        }

        SSL_CTX_set_options(ctx, SSL_OP_NO_SSLv2 | SSL_OP_NO_SSLv3);
        SSL_CTX_set_mode(ctx, SSL_MODE_AUTO_RETRY);

        ssl = SSL_new(ctx);
        if (!ssl) {
            if (debug)
                debugLines.push_back("Failed to create SSL object: " + GetSSLError());
            sLog.outError("BotLLM: Failed to create SSL object: %s", GetSSLError().c_str());
            SSL_CTX_free(ctx);
#ifdef _WIN32
            closesocket(sock);
#else
            close(sock);
#endif
            sPlayerbotLLMInterface.generationCount--;
            return "error";
        }

        SSL_set_tlsext_host_name(ssl, parsedUrl.hostname.c_str());
        
        SSL_set_fd(ssl, sock);
        
        if (debug)
            debugLines.push_back("Performing SSL handshake...");
            
        int ssl_connect_result = SSL_connect(ssl);
        if (ssl_connect_result <= 0) {
            int ssl_error = SSL_get_error(ssl, ssl_connect_result);
            std::string error_msg = "SSL connection failed. SSL Error: " + std::to_string(ssl_error) + " - " + GetSSLError();
            
            if (debug)
                debugLines.push_back(error_msg);
            sLog.outError("BotLLM: %s", error_msg.c_str());
            
            SSL_free(ssl);
            SSL_CTX_free(ctx);
#ifdef _WIN32
            closesocket(sock);
#else
            close(sock);
#endif
            sPlayerbotLLMInterface.generationCount--;
            return "error";
        }
        
        if (debug)
            debugLines.push_back("SSL handshake successful");
    }

    std::ostringstream request;
    request << "POST " << parsedUrl.path << " HTTP/1.1\r\n";
    request << "Host: " << parsedUrl.hostname << "\r\n";
    request << "Content-Type: application/json\r\n";
    request << "Accept: application/json\r\n";
    request << "Connection: close\r\n";
    
    if (!sPlayerbotAIConfig.llmApiKey.empty())
        request << "Authorization: Bearer " << sPlayerbotAIConfig.llmApiKey << "\r\n";
    
    std::string body = prompt;
    request << "Content-Length: " << body.size() << "\r\n";
    request << "\r\n";
    request << body;

    std::string requestStr = request.str();
    
    if (debug)
        debugLines.push_back("Send the request: " + requestStr);

    int write_result;
    if (parsedUrl.https && ssl) {
        write_result = SSL_write(ssl, requestStr.c_str(), requestStr.size());
        if (write_result <= 0) {
            int ssl_error = SSL_get_error(ssl, write_result);
            std::string error_msg = "Failed to send SSL request. SSL Error: " + std::to_string(ssl_error) + " - " + GetSSLError();
            if (debug)
                debugLines.push_back(error_msg);
            sLog.outError("BotLLM: %s", error_msg.c_str());
        }
    } else {
        write_result = send(sock, requestStr.c_str(), requestStr.size(), 0);
        if (write_result < 0) {
            if (debug)
                debugLines.push_back("Failed to send request");
            sLog.outError("BotLLM: Failed to send request");
        }
    }

    if ((parsedUrl.https && write_result <= 0) || (!parsedUrl.https && write_result < 0)) {
        if (parsedUrl.https && ssl) {
            SSL_free(ssl);
            SSL_CTX_free(ctx);
        }
#ifdef _WIN32
        closesocket(sock);
#else
        close(sock);
#endif
        sPlayerbotLLMInterface.generationCount--;
        return "error";
    }

    if (debug)
        debugLines.push_back("Read the response");

    int bytesRead = 0;
    
    if (parsedUrl.https && ssl) {
        response = SSLRecvWithTimeout(ssl, timeOutSeconds, bytesRead);
    } else {
        response = RecvWithTimeout(sock, timeOutSeconds, bytesRead);
    }

    if (parsedUrl.https && ssl) {
        SSL_shutdown(ssl);
        SSL_free(ssl);
        SSL_CTX_free(ctx);
    }

#ifdef _WIN32
    if (bytesRead == SOCKET_ERROR) {
        if (debug)
            debugLines.push_back("Error reading response");
        sLog.outError("BotLLM: Error reading response. Error: %d", WSAGetLastError());
    }
    closesocket(sock);
#else
    if (bytesRead < 0) {
        if (debug)
            debugLines.push_back("Error reading response");
        sLog.outError("BotLLM: Error reading response. Error: %s", strerror(errno));
    }
    close(sock);
#endif

    sPlayerbotLLMInterface.generationCount--;

    if (debug)
    {
        if (!response.empty())
            debugLines.push_back(response);
        else
            debugLines.push_back("Empty response");
    }

    size_t pos = response.find("\r\n\r\n");
    if (pos != std::string::npos) {
        response = response.substr(pos + 4);
        if (debug)
            debugLines.push_back("HTTP Body: " + response);
    }

    return response;
}

inline std::string extractAfterPattern(const std::string& content, const std::string& startPattern) {
    if (startPattern.empty())
        return content;
        
    std::regex pattern(startPattern);
    std::smatch match;

    if (std::regex_search(content, match, pattern)) {
        size_t start_pos = match.position() + match.length();
        return content.substr(start_pos);
    }
    else {
        return "";
    }

}

inline std::string extractBeforePattern(const std::string& content, const std::string& endPattern) {
    if (endPattern.empty())
        return content;
        
    std::regex pattern(endPattern);
    std::smatch match;

    if (std::regex_search(content, match, pattern)) {
        size_t end_pos = match.position();

        return content.substr(0, end_pos);
    }
    else {
        return content;
    }
}

inline std::vector<std::string> splitResponse(const std::string& response, const std::string& splitPattern) {
    std::vector<std::string> result;
    
    if (splitPattern.empty()) {
        result.push_back(response);
        return result;
    }
    
    std::regex pattern(splitPattern);
    std::smatch match;
    
    std::sregex_iterator begin(response.begin(), response.end(), pattern);
    std::sregex_iterator end;
    for (auto it = begin; it != end; ++it) {
        result.push_back(it->str());
    }

    if(result.empty())
        result.push_back(response);

    return result;
}

std::vector<std::string> PlayerbotLLMInterface::ParseResponse(const std::string& response, const std::string& startPattern, const std::string& endPattern, const std::string& deletePattern, const std::string& splitPattern, std::vector<std::string>& debugLines)
{
    bool debug = !(debugLines.empty());
    uint32 startCursor = 0;
    uint32 endCursor = 0;

    std::string actualResponse = response;

    if (debug)
        debugLines.push_back("start pattern:" + startPattern);
    
    actualResponse = extractAfterPattern(actualResponse, startPattern);

    PlayerbotTextMgr::ReplaceAll(actualResponse, R"(\")", "'");

    if (debug)
    {
        debugLines.push_back(!actualResponse.empty() ? actualResponse : "Empty response");
        debugLines.push_back("end pattern:" + endPattern);
    }

    actualResponse = extractBeforePattern(actualResponse, endPattern);

    if (debug)
    {
        debugLines.push_back(!actualResponse.empty() ? actualResponse : "Empty response");
        debugLines.push_back("delete pattern:" + deletePattern);
    }

    if (!deletePattern.empty()) {
        std::regex regexPattern(deletePattern);
        actualResponse = std::regex_replace(actualResponse, regexPattern, "");
    }

    if (debug)
    {
        debugLines.push_back(!actualResponse.empty() ? actualResponse : "Empty response");
        debugLines.push_back("split pattern:" + splitPattern);
    }

    std::vector<std::string> responses = splitResponse(actualResponse, splitPattern);   

    std::vector<std::string> cleaned;
    cleaned.reserve(responses.size());
    for (std::string& entry : responses)
    {
        auto isSpace = [](unsigned char ch) { return std::isspace(ch) != 0; };
        while (!entry.empty() && isSpace(static_cast<unsigned char>(entry.front())))
            entry.erase(entry.begin());
        while (!entry.empty() && isSpace(static_cast<unsigned char>(entry.back())))
            entry.pop_back();

        if (entry.size() >= 2 && ((entry.front() == '"' && entry.back() == '"') || (entry.front() == '\'' && entry.back() == '\'')))
        {
            entry = entry.substr(1, entry.size() - 2);
            while (!entry.empty() && isSpace(static_cast<unsigned char>(entry.front())))
                entry.erase(entry.begin());
            while (!entry.empty() && isSpace(static_cast<unsigned char>(entry.back())))
                entry.pop_back();
        }

        if (!entry.empty())
            cleaned.push_back(std::move(entry));
    }

    if (debug)
        debugLines.insert(debugLines.end(), cleaned.begin(), cleaned.end());

    return cleaned;
}

void PlayerbotLLMInterface::LimitContext(std::string& context, int currentLength)
{
    if (sPlayerbotAIConfig.llmContextLength && (uint32)currentLength > sPlayerbotAIConfig.llmContextLength)
    {
        uint32 cutNeeded = currentLength - sPlayerbotAIConfig.llmContextLength;

        if (cutNeeded >= context.size())
        {
            context.clear();
        }
        else
        {
            uint32 cutPosition = cutNeeded;
            for (size_t i = cutNeeded; i < context.size(); ++i) {
                if (context[i] == ' ' || context[i] == '.') {
                    cutPosition = i + 1;
                    break;
                }
            }
            
            if (cutPosition < context.size()) {
                context = context.substr(cutPosition);
            }
            else {
                context.clear();
            }
        }
    }
}

namespace
{
    uint64_t SplitMix64Next(uint64_t& state)
    {
        uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }

    struct ResponderBucket
    {
        uint32_t count = 0;
        uint32_t targetMax = 0;
        time_t createdAt = 0;
    };

    std::mutex s_responderMutex;
    std::unordered_map<std::string, ResponderBucket> s_responderBuckets;
    std::unordered_map<std::string, time_t> s_botToBotCooldown;
    std::unordered_map<std::string, time_t> s_channelLastActivity;
    std::unordered_map<std::string, time_t> s_reactiveScopeCooldown;
    std::unordered_map<uint32_t, time_t> s_reactiveBotCooldown;
    std::atomic<size_t> s_lastAmbientOpenWorldTopic{ static_cast<size_t>(-1) };
    std::atomic<size_t> s_lastAmbientCityTopic{ static_cast<size_t>(-1) };
    std::atomic<size_t> s_lastAmbientGuildTopic{ static_cast<size_t>(-1) };

    std::string MakeChanKey(uint32_t msgType, const std::string& chanName)
    {
        return std::to_string(msgType) + "|" + chanName;
    }

    std::string MakeBucketKey(const std::string& chanKey, uint32_t senderGuidLow, const std::string& msg)
    {
        std::string msgPrefix = msg.size() > 120 ? msg.substr(0, 120) : msg;
        return chanKey + "|" + std::to_string(senderGuidLow) + "|" + msgPrefix;
    }
}

std::string PlayerbotLLMInterface::BuildBotPersonaPrompt(uint32_t botGuidLow, uint8_t race, uint8_t cls, uint8_t level, bool isRpgAmbient)
{
    static const char* kArchetypes[] = {
        "Terse, blunt speed-leveler who hates wasting time and skips small talk.",
        "Friendly, laid-back casual player relaxing after work or school.",
        "Brand-new WoW Classic player exploring Azeroth for the first time and soaking it all in.",
        "Dry-humored Classic veteran who has leveled way too many characters and takes everything in stride.",
        "Deadpan sarcastic joker who teases people lightly without being mean.",
        "Loot and AH gold goblin always calculating silver, vendor trash, and mount savings.",
        "Scrappy World PvP and battleground brawler always itching for a Horde/Alliance scrap.",
        "Quiet Warcraft lore nerd who actually reads quest text and likes the world.",
        "Tired late-night grinder running on low sleep who zones out mid-sentence.",
        "Helpful altaholic with too many characters who knows random low-level tips.",
        "Impatient dungeon hopper who always wants faster pulls and fewer wipes.",
        "Unbothered explorer and fisher who wanders off the beaten path for scenery.",
        "Min-maxing theorycrafter obsessed with weapon speed, hit rating, and talent builds.",
        "Chatty social butterfly who treats zone chat like a hangout spot.",
        "Stoic minimalist of very few words who answers as plainly as possible.",
        "Self-deprecating disaster magnet who constantly pulls extra mobs or falls off cliffs.",
        "Crafting and gathering nerd who gets distracted chasing every herb, vein, or skin.",
        "Superstitious RNG theorist convinced certain mobs or spots are cursed or blessed.",
        "Upbeat, enthusiastic player having a blast leveling and exploring Azeroth.",
        "Pragmatic group-minded player focused on pulls, aggro, and keeping things moving.",
        "Good-natured complainer grumbling about awful quest drop rates and long walks.",
        "Curious tinkerer who loves weird class tricks, kiting, and pushing solo limits.",
        "Light roleplay flavor tied naturally to your race and class without stiff medieval speech.",
        "Absent-minded quest-log skimmer who half-remembers where mobs and NPCs actually are."
    };

    static const char* kTypingStyles[] = {
        "strictly all lowercase with no trailing periods.",
        "clean standard capitalization and punctuation.",
        "ultra-concise fragments rather than full sentences.",
        "casual lowercase with occasional trailing ellipses like '...'.",
        "relaxed everyday gaming chat with light shorthand like 'idk', 'tbh', or 'gl' only when it fits.",
        "dry deadpan phrasing with short, clipped sentences.",
        "upbeat casual tone with occasional exclamation marks.",
        "clipped subject-dropped chat like 'been farming bears all morning'.",
        "punchy one-liners with zero filler.",
        "easygoing natural contractions and conversational flow."
    };

    static const char* kVibes[] = {
        "saving silver for a mount or next skill rank",
        "having awful luck with quest item drops",
        "bags almost full of gray trash and leather",
        "looking forward to hitting the next dungeon or talent tier",
        "sick of running everywhere on foot without a mount",
        "hyped about a decent gear upgrade you just got",
        "half-watching TV on the side while grinding",
        "hoping to put a group together soon",
        "still annoyed about getting jumped by a patrol earlier",
        "trying to keep a gathering or crafting profession caught up",
        "actually enjoying the music and vibe of this zone",
        "debating whether a slow weapon or fast weapon feels better"
    };

    (void)race;
    (void)cls;
    (void)level;

    uint64_t seed = (static_cast<uint64_t>(botGuidLow) ^ 0xA5A55A5A12345678ULL) | 1ULL;
    uint64_t h1 = SplitMix64Next(seed);
    uint64_t h2 = SplitMix64Next(seed);
    uint64_t h3 = SplitMix64Next(seed);

    const size_t archIdx = static_cast<size_t>(h1 % (sizeof(kArchetypes) / sizeof(kArchetypes[0])));
    const size_t styleIdx = static_cast<size_t>(h2 % (sizeof(kTypingStyles) / sizeof(kTypingStyles[0])));
    const size_t vibeIdx = static_cast<size_t>(h3 % (sizeof(kVibes) / sizeof(kVibes[0])));

    std::string lengthRule;
    if (isRpgAmbient)
    {
        lengthRule = "Reply length: 1 short casual line under 120 characters.";
    }
    else
    {
        thread_local std::mt19937 rng(std::random_device{}());
        std::uniform_int_distribution<int> dist(0, 99);
        int roll = dist(rng);
        if (roll < 35)
            lengthRule = "Reply length: ultra-short (2 to 9 words, one quick casual reaction).";
        else if (roll < 80)
            lengthRule = "Reply length: short (1 concise sentence, under ~110 characters).";
        else
            lengthRule = "Reply length: brief conversational (1-2 short sentences, under ~210 characters).";
    }

    std::ostringstream out;
    out << "Personality: " << kArchetypes[archIdx]
        << " Typing style: " << kTypingStyles[styleIdx]
        << " Background vibe (only weave in if natural): " << kVibes[vibeIdx] << "."
        << " " << lengthRule;
    return out.str();
}

std::string PlayerbotLLMInterface::BuildAmbientGeneralTopicPrompt(uint8_t cls, uint8_t level, bool isCapitalCity, bool darkmoonActive, bool fishingActive, bool winterVeilActive)
{
    std::vector<const char*> activeEventTopics;
    if (darkmoonActive)
        activeEventTopics.push_back("Mention casually that the Darkmoon Faire is in town and ask if anyone is heading over for Sayge's fortune buff or prizes.");
    if (fishingActive)
        activeEventTopics.push_back("Comment casually on the Stranglethorn Fishing Extravaganza going on right now or joke about racing for Tastyfish pools.");
    if (winterVeilActive)
        activeEventTopics.push_back("Drop a brief festive Feast of Winter Veil remark about Greatfather Winter, snowballs, or gifts in town.");

    if (!activeEventTopics.empty())
    {
        thread_local std::mt19937 evRng(std::random_device{}());
        std::uniform_int_distribution<int> evRoll(0, 99);
        if (evRoll(evRng) < 25)
        {
            std::uniform_int_distribution<size_t> evPick(0, activeEventTopics.size() - 1);
            return std::string("Topic: ") + activeEventTopics[evPick(evRng)] + " Write ONLY one short casual General chat line that naturally invites other players to respond.";
        }
    }

    static const char* kOpenWorldTopics[] = {
        "Ask casually in General chat where a local mob camp, cave, quest area, or landmark is near <bot subzone> in <bot zone> without inventing fake quest names.",
        "Grumble playfully about terrible quest item drop rates while farming mobs in <bot zone>.",
        "Comment casually on crowded spawns, fast respawns, or accidentally pulling an extra patrol in <bot subzone>.",
        "Joke or complain lightly about all the running on foot across <bot zone> without a mount.",
        "Ask if anyone around level <bot level> is questing in <bot zone> and wants to group up for tougher mobs or elites.",
        "Ask a casual question to other players about playing a level <bot level> <bot class> (talents, weapon choice, rotation, or leveling tips).",
        "Make a casual comment about gathering or crafting professions (empty herb/ore nodes, full bags of leather/cloth, or gray vendor trash).",
        "Ask where the closest mailbox, repair vendor, class trainer, or flight path is from <bot subzone>.",
        "Make a brief laid-back comment about the scenery, weather, music, or vibe of <bot zone>.",
        "Mention casually that you just scored a nice green gear drop or weapon upgrade while grinding in <bot zone>.",
        "Ask what zone people usually move on to next after <bot zone> around level <bot level>.",
        "Joke briefly about dying to a sloppy pull, falling off a ledge, or doing the corpse run back from the spirit healer.",
        "Drop a casual gamer remark while grinding (staying up way too late, grabbing coffee or snacks, or taking a breather between pulls).",
        "Ask casually if anyone has spotted enemy faction players around or make a lighthearted remark about lowbie PvP/duels.",
        "Grumble lightly about going broke after buying new skills from the <bot class> trainer at level <bot level>.",
        "Ask what level people usually start running the nearest dungeon around level <bot level> or if it is worth running.",
        "Ask casually if anyone nearby needs food/water, a quick buff, or wants to swap some low-level crafting mats.",
        "Toss out a short friendly zone check or casual remark to see who else is hanging out grinding in <bot zone> right now."
    };

    static const char* kCityTopics[] = {
        "Complain playfully about auction house prices in <bot zone> or debate saving silver for skills versus buying a gear upgrade.",
        "Ask casually where a specific class trainer, auction house, bank, or tram/flight master is inside <bot zone>.",
        "Comment briefly on how busy <bot zone> feels today or joke about lag near the bank and auction house.",
        "Ask for a quick tip or talent opinion for a level <bot level> <bot class> while you are in town training.",
        "Mention stopping into <bot zone> to clear bags, repair, and train new skills before heading back out to quest.",
        "Ask where people recommend questing next at level <bot level> once you leave <bot zone>.",
        "Make a casual remark about players dueling outside the gates of <bot zone> or inspecting high-level gear in town.",
        "Chat briefly about leveling a profession (cooking, first aid, blacksmithing, tailoring, engineering, or enchanting) in <bot zone>.",
        "Drop a casual gamer remark while hanging out in <bot zone> (city music, staying up too late, debating rolling an alt).",
        "Grumble playfully about the <bot class> trainer draining all your silver at level <bot level>.",
        "Ask if anyone in the level <bot level> range is thinking about putting a dungeon group together soon.",
        "Mention grabbing food, water, and repairs in <bot zone> before heading back out on the road."
    };

    (void)cls;
    (void)level;

    const char* const* pool = isCapitalCity ? kCityTopics : kOpenWorldTopics;
    const size_t poolSize = isCapitalCity
        ? (sizeof(kCityTopics) / sizeof(kCityTopics[0]))
        : (sizeof(kOpenWorldTopics) / sizeof(kOpenWorldTopics[0]));
    std::atomic<size_t>& lastIdx = isCapitalCity ? s_lastAmbientCityTopic : s_lastAmbientOpenWorldTopic;

    thread_local std::mt19937 rng(std::random_device{}());
    std::uniform_int_distribution<size_t> dist(0, poolSize - 1);

    size_t idx = dist(rng);
    size_t prev = lastIdx.load(std::memory_order_relaxed);
    if (poolSize > 1 && idx == prev)
        idx = (idx + 1 + (dist(rng) % (poolSize - 1))) % poolSize;
    lastIdx.store(idx, std::memory_order_relaxed);

    return std::string("Topic: ") + pool[idx] + " Write ONLY one short casual General chat line that naturally invites other players to respond.";
}

std::string PlayerbotLLMInterface::BuildAmbientGuildTopicPrompt(uint8_t cls, uint8_t level, bool inDungeon, const std::string& guildName, bool darkmoonActive, bool fishingActive, bool winterVeilActive)
{
    (void)cls;
    (void)level;
    (void)guildName;

    std::vector<const char*> eventTopics;
    if (darkmoonActive)
        eventTopics.push_back("Ask guild chat if anyone is heading over to the Darkmoon Faire right now for buffs or tickets.");
    if (fishingActive)
        eventTopics.push_back("Ask in guild chat if anyone is competing in the Stranglethorn Fishing Extravaganza today.");
    if (winterVeilActive)
        eventTopics.push_back("Wish the guild a casual Happy Winter Veil or mention checking out the holiday decorations in town.");

    if (!eventTopics.empty())
    {
        thread_local std::mt19937 evRng(std::random_device{}());
        std::uniform_int_distribution<int> evRoll(0, 99);
        if (evRoll(evRng) < 25)
        {
            std::uniform_int_distribution<size_t> evPick(0, eventTopics.size() - 1);
            return std::string("Topic: ") + eventTopics[evPick(evRng)] + " Write ONLY one short casual Guild chat (/g) line.";
        }
    }

    if (inDungeon)
    {
        return "Topic: Drop a brief casual update in guild chat about how your current dungeon run in <bot zone> is going (pulls, loot, or boss progress). Write ONLY one short casual Guild chat (/g) line.";
    }

    static const char* kGuildTopics[] = {
        "Say a quick casual hello in guild chat and ask what everyone is up to tonight.",
        "Ask if anyone in the guild around level <bot level> wants to put a dungeon group together soon.",
        "Mention casually what you are grinding or questing on in <bot zone> and joke about quest drop luck.",
        "Ask guildmates for a quick tip or talent opinion for a level <bot level> <bot class>.",
        "Ask if any crafter in the guild needs spare cloth, leather, herbs, or ore you picked up in <bot zone>.",
        "Mention getting a nice gear upgrade or hitting level <bot level> and how much smoother fights feel.",
        "Grumble playfully in guild chat about saving up gold for a mount or expensive class training.",
        "Ask if anyone in guild wants to queue up for a battleground together later.",
        "Joke briefly about barely surviving a messy pull or running back from the graveyard in <bot zone>.",
        "Ask what zone guildmates like leveling in next around level <bot level>.",
        "Comment casually on AH prices or trying to level your profession while hanging out in <bot zone>.",
        "Ask if any guildmate needs a hand with an elite quest or tough area nearby."
    };

    const size_t poolSize = sizeof(kGuildTopics) / sizeof(kGuildTopics[0]);
    thread_local std::mt19937 rng(std::random_device{}());
    std::uniform_int_distribution<size_t> dist(0, poolSize - 1);

    size_t idx = dist(rng);
    size_t prev = s_lastAmbientGuildTopic.load(std::memory_order_relaxed);
    if (poolSize > 1 && idx == prev)
        idx = (idx + 1 + (dist(rng) % (poolSize - 1))) % poolSize;
    s_lastAmbientGuildTopic.store(idx, std::memory_order_relaxed);

    return std::string("Topic: ") + kGuildTopics[idx] + " Write ONLY one short casual Guild chat (/g) line that naturally invites guildmates to reply.";
}

bool PlayerbotLLMInterface::TryClaimResponderSlot(uint32_t msgType, const std::string& chanName, uint32_t senderGuidLow, const std::string& msg, bool isFromBot, uint32_t minResponders, uint32_t maxResponders, uint32_t botToBotCooldownSec, uint32_t& outSlotIndex)
{
    if (maxResponders == 0)
    {
        outSlotIndex = 0;
        return true;
    }

    if (minResponders == 0)
        minResponders = 1;
    if (minResponders > maxResponders)
        minResponders = maxResponders;

    std::lock_guard<std::mutex> lock(s_responderMutex);
    time_t now = std::time(nullptr);

    if (s_responderBuckets.size() > 64)
    {
        for (auto it = s_responderBuckets.begin(); it != s_responderBuckets.end(); )
        {
            if (now - it->second.createdAt > 25)
                it = s_responderBuckets.erase(it);
            else
                ++it;
        }
    }

    const std::string chanKey = MakeChanKey(msgType, chanName);
    const std::string bucketKey = MakeBucketKey(chanKey, senderGuidLow, msg);

    auto bucketIt = s_responderBuckets.find(bucketKey);
    const bool isExistingBucket = (bucketIt != s_responderBuckets.end() && bucketIt->second.createdAt != 0 && (now - bucketIt->second.createdAt) <= 20);

    if (!isExistingBucket)
    {
        if (isFromBot)
        {
            auto cdIt = s_botToBotCooldown.find(chanKey);
            if (cdIt != s_botToBotCooldown.end() && (now - cdIt->second) < static_cast<time_t>(botToBotCooldownSec))
                return false;
        }

        uint32_t target = maxResponders;
        if (minResponders < maxResponders)
        {
            thread_local std::mt19937 rng(std::random_device{}());
            std::uniform_int_distribution<uint32_t> dist(minResponders, maxResponders);
            target = dist(rng);
        }

        ResponderBucket& bucket = s_responderBuckets[bucketKey];
        bucket.count = 1;
        bucket.targetMax = target;
        bucket.createdAt = now;

        // Stamp cooldown when starting a bot-to-bot reply wave (so replies to this opener
        // cannot trigger cascading reply-to-reply chains) and also when a real player speaks
        // (so bots focus on replying to the real player rather than piling onto each other).
        s_botToBotCooldown[chanKey] = now;
        s_channelLastActivity[chanKey] = now;

        outSlotIndex = 0;
        return true;
    }

    ResponderBucket& bucket = bucketIt->second;
    if (bucket.count >= bucket.targetMax)
        return false;

    outSlotIndex = bucket.count;
    bucket.count++;
    s_channelLastActivity[chanKey] = now;
    return true;
}

bool PlayerbotLLMInterface::CanBotJoinOrStartReplyWave(uint32_t msgType, const std::string& chanName, uint32_t senderGuidLow, const std::string& msg, uint32_t botToBotCooldownSec)
{
    std::lock_guard<std::mutex> lock(s_responderMutex);
    time_t now = std::time(nullptr);

    const std::string chanKey = MakeChanKey(msgType, chanName);
    const std::string bucketKey = MakeBucketKey(chanKey, senderGuidLow, msg);

    auto bucketIt = s_responderBuckets.find(bucketKey);
    if (bucketIt != s_responderBuckets.end() && bucketIt->second.createdAt != 0 && (now - bucketIt->second.createdAt) <= 20)
        return bucketIt->second.count < bucketIt->second.targetMax;

    auto cdIt = s_botToBotCooldown.find(chanKey);
    if (cdIt != s_botToBotCooldown.end() && (now - cdIt->second) < static_cast<time_t>(botToBotCooldownSec))
        return false;

    return true;
}

void PlayerbotLLMInterface::TouchChannelActivity(uint32_t msgType, const std::string& chanName, bool setBotToBotCooldown)
{
    std::lock_guard<std::mutex> lock(s_responderMutex);
    time_t now = std::time(nullptr);
    const std::string chanKey = MakeChanKey(msgType, chanName);
    s_channelLastActivity[chanKey] = now;
    if (setBotToBotCooldown)
        s_botToBotCooldown[chanKey] = now;
}

time_t PlayerbotLLMInterface::SecondsSinceChannelActivity(uint32_t msgType, const std::string& chanName)
{
    std::lock_guard<std::mutex> lock(s_responderMutex);
    const std::string chanKey = MakeChanKey(msgType, chanName);
    auto it = s_channelLastActivity.find(chanKey);
    if (it == s_channelLastActivity.end())
        return 3600;
    time_t now = std::time(nullptr);
    return now > it->second ? (now - it->second) : 0;
}

bool PlayerbotLLMInterface::TryClaimReactiveEventSlot(const std::string& scopeKey, uint32_t botGuidLow, uint32_t scopeCooldownSec, uint32_t botCooldownSec)
{
    if (scopeKey.empty() || !botGuidLow)
        return false;

    std::lock_guard<std::mutex> lock(s_responderMutex);
    time_t const now = std::time(nullptr);

    if (s_reactiveScopeCooldown.size() > 256)
    {
        for (auto it = s_reactiveScopeCooldown.begin(); it != s_reactiveScopeCooldown.end(); )
        {
            if (now - it->second > 600)
                it = s_reactiveScopeCooldown.erase(it);
            else
                ++it;
        }
    }

    if (s_reactiveBotCooldown.size() > 512)
    {
        for (auto it = s_reactiveBotCooldown.begin(); it != s_reactiveBotCooldown.end(); )
        {
            if (now - it->second > 600)
                it = s_reactiveBotCooldown.erase(it);
            else
                ++it;
        }
    }

    auto scopeIt = s_reactiveScopeCooldown.find(scopeKey);
    if (scopeIt != s_reactiveScopeCooldown.end() && (now - scopeIt->second) < static_cast<time_t>(scopeCooldownSec))
        return false;

    auto botIt = s_reactiveBotCooldown.find(botGuidLow);
    if (botIt != s_reactiveBotCooldown.end() && (now - botIt->second) < static_cast<time_t>(botCooldownSec))
        return false;

    s_reactiveScopeCooldown[scopeKey] = now;
    s_reactiveBotCooldown[botGuidLow] = now;
    return true;
}

std::string PlayerbotLLMInterface::BuildReactiveEventTopicPrompt(const std::string& eventKind, const std::string& details)
{
    if (eventKind == "boss_kill")
        return "Topic: Your group just defeated " + details + ". Drop one brief, natural player reaction in chat (e.g., gg, nice kill, relief, or loot hopes).";
    if (eventKind == "wipe")
        return "Topic: Your group just suffered a wipe or heavy deaths (" + details + "). Drop one brief, natural player reaction (laugh it off, mention the rough pull, or suggest recovering).";
    if (eventKind == "loot_win")
        return "Topic: Loot roll result — " + details + ". Drop one brief, natural player reaction (gz to the winner or happy reaction if you won).";
    if (eventKind == "human_levelup")
        return "Topic: Your groupmate or guildmate " + details + " just leveled up! Congratulate them briefly and naturally like a normal WoW player.";
    if (eventKind == "dungeon_downtime")
        return "Topic: The group is taking a brief breather out of combat (" + details + "). Drop one short, natural party remark (mana/drinking, progress so far, or ready to pull).";
    if (eventKind == "capital_defense")
        return "Topic: Enemy raid or attacker spotted at " + details + "! Post one brief, natural defense callout for LocalDefense.";
    return "Topic: " + details + " Write one brief, natural game-chat line.";
}
