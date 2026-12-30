#pragma once

#if defined(SARP_USE_SYSTEM_DROGON)
#include <drogon/HttpAppFramework.h>
#include <drogon/HttpController.h>
#include <drogon/HttpRequest.h>
#include <drogon/HttpResponse.h>
#else

#include <json/json.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cctype>
#include <csignal>
#include <cstring>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace drogon
{

enum HttpMethod
{
    Get = 0,
    Post,
    Put,
    Patch,
    Delete,
    Options,
    Invalid
};

enum HttpStatusCode
{
    k200OK = 200,
    k201Created = 201,
    k204NoContent = 204,
    k400BadRequest = 400,
    k401Unauthorized = 401,
    k403Forbidden = 403,
    k404NotFound = 404,
    k409Conflict = 409,
    k422UnprocessableEntity = 422,
    k429TooManyRequests = 429,
    k500InternalServerError = 500
};

class HttpRequest
{
public:
    HttpMethod method() const
    {
        return method_;
    }

    void setMethod(HttpMethod m)
    {
        method_ = m;
    }

    const std::string &path() const
    {
        return path_;
    }

    void setPath(std::string p)
    {
        path_ = std::move(p);
    }

    const std::string &body() const
    {
        return body_;
    }

    void setBody(std::string b)
    {
        body_ = std::move(b);
        jsonParsed_ = false;
        jsonPtr_.reset();
    }

    std::string getHeader(std::string key) const
    {
        for (char &c : key)
        {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        auto it = headers_.find(key);
        return (it != headers_.end()) ? it->second : std::string{};
    }

    void addHeader(std::string key, std::string value)
    {
        for (char &c : key)
        {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        headers_[std::move(key)] = std::move(value);
    }

    std::string getParameter(const std::string &key) const
    {
        auto it = queryParams_.find(key);
        return (it != queryParams_.end()) ? it->second : std::string{};
    }

    void setParameter(std::string key, std::string value)
    {
        queryParams_[std::move(key)] = std::move(value);
    }

    std::shared_ptr<Json::Value> getJsonObject() const
    {
        if (jsonParsed_)
        {
            return jsonPtr_;
        }
        jsonParsed_ = true;
        if (body_.empty())
        {
            return nullptr;
        }
        Json::CharReaderBuilder builder;
        std::string errs;
        std::istringstream iss(body_);
        auto val = std::make_shared<Json::Value>();
        if (Json::parseFromStream(builder, iss, val.get(), &errs))
        {
            jsonPtr_ = val;
        }
        return jsonPtr_;
    }

    const std::string &peerAddr() const
    {
        return peerIp_;
    }

    void setPeerAddr(std::string ip)
    {
        peerIp_ = std::move(ip);
    }

private:
    HttpMethod method_{Get};
    std::string path_;
    std::string body_;
    std::string peerIp_{"127.0.0.1"};
    std::unordered_map<std::string, std::string> headers_;
    std::unordered_map<std::string, std::string> queryParams_;
    mutable bool jsonParsed_{false};
    mutable std::shared_ptr<Json::Value> jsonPtr_;
};

using HttpRequestPtr = std::shared_ptr<HttpRequest>;

class HttpResponse
{
public:
    static std::shared_ptr<HttpResponse> newHttpResponse()
    {
        return std::make_shared<HttpResponse>();
    }

    static std::shared_ptr<HttpResponse> newHttpJsonResponse(const Json::Value &data)
    {
        auto resp = std::make_shared<HttpResponse>();
        Json::StreamWriterBuilder writer;
        writer["indentation"] = "";
        resp->setBody(Json::writeString(writer, data));
        resp->addHeader("Content-Type", "application/json; charset=utf-8");
        return resp;
    }

    void setStatusCode(HttpStatusCode code)
    {
        statusCode_ = code;
    }

    HttpStatusCode statusCode() const
    {
        return statusCode_;
    }

    void setBody(std::string b)
    {
        body_ = std::move(b);
    }

    const std::string &body() const
    {
        return body_;
    }

    void addHeader(std::string key, std::string val)
    {
        headers_[std::move(key)] = std::move(val);
    }

    const std::map<std::string, std::string> &headers() const
    {
        return headers_;
    }

private:
    HttpStatusCode statusCode_{k200OK};
    std::string body_;
    std::map<std::string, std::string> headers_;
};

using HttpResponsePtr = std::shared_ptr<HttpResponse>;
using DrogonCallback = std::function<void(const HttpResponsePtr &)>;
using RouteHandler = std::function<void(const HttpRequestPtr &, DrogonCallback &&)>;

class HttpAppFramework
{
public:
    static HttpAppFramework &instance()
    {
        static HttpAppFramework app;
        return app;
    }

    HttpAppFramework &addListener(const std::string &ip, uint16_t port)
    {
        bindIp_ = ip;
        bindPort_ = port;
        return *this;
    }

    HttpAppFramework &setThreadNum(size_t num)
    {
        threadNum_ = (num == 0) ? 4 : num;
        return *this;
    }

    HttpAppFramework &loadConfigFile(const std::string &)
    {
        return *this;
    }

    void registerHandler(const std::string &pathPattern, HttpMethod method, RouteHandler handler)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        routes_.push_back(RouteEntry{pathPattern, method, std::move(handler)});
    }

    void quit()
    {
        running_.store(false);
        if (serverFd_ >= 0)
        {
            ::shutdown(serverFd_, SHUT_RDWR);
            ::close(serverFd_);
            serverFd_ = -1;
        }
    }

    void dispatch(const HttpRequestPtr &req, DrogonCallback callback)
    {
        std::string realmHdr = req->getHeader("x-realm-id");
        if (realmHdr.empty())
        {
            realmHdr = req->getHeader("x-sarp-realm");
        }
        const std::string realmTag = realmHdr.empty() ? "default" : realmHdr;
        const std::string mStr = methodText(req->method());
        const std::string pathStr = req->path();

        auto loggedCallback = [callback = std::move(callback), mStr, pathStr, realmTag](const HttpResponsePtr &resp) {
            static std::mutex sLogMutex;
            const int code = static_cast<int>(resp->statusCode());
            const std::string line = "[sarpEngine] [HTTP] " + mStr + " " + pathStr +
                                     " (realm=" + realmTag + ", status=" + std::to_string(code) + ")\n";
            {
                std::lock_guard<std::mutex> logLock(sLogMutex);
                if (code >= 400)
                {
                    std::cerr << line << std::flush;
                }
                else
                {
                    std::cout << line << std::flush;
                }
            }
            callback(resp);
        };

        RouteHandler matchedHandler;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            for (const auto &route : routes_)
            {
                if (route.method == req->method() && route.pattern == req->path())
                {
                    matchedHandler = route.handler;
                    break;
                }
            }
        }
        if (!matchedHandler)
        {
            Json::Value err;
            err["ok"] = false;
            err["error"] = "ENDPOINT_NOT_FOUND";
            err["path"] = req->path();
            auto resp = HttpResponse::newHttpJsonResponse(err);
            resp->setStatusCode(k404NotFound);
            loggedCallback(resp);
            return;
        }
        try
        {
            matchedHandler(req, std::move(loggedCallback));
        }
        catch (const std::exception &ex)
        {
            Json::Value err;
            err["ok"] = false;
            err["error"] = "INTERNAL_SERVER_ERROR";
            err["details"] = ex.what();
            auto resp = HttpResponse::newHttpJsonResponse(err);
            resp->setStatusCode(k500InternalServerError);
            loggedCallback(resp);
        }
    }

    void run()
    {
        serverFd_ = ::socket(AF_INET, SOCK_STREAM, 0);
        if (serverFd_ < 0)
        {
            throw std::runtime_error("Failed to create listening socket");
        }
        int opt = 1;
        ::setsockopt(serverFd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(bindPort_);
        addr.sin_addr.s_addr = INADDR_ANY;
        if (!bindIp_.empty() && bindIp_ != "0.0.0.0")
        {
            ::inet_pton(AF_INET, bindIp_.c_str(), &addr.sin_addr);
        }

        if (::bind(serverFd_, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) < 0)
        {
            ::close(serverFd_);
            serverFd_ = -1;
            throw std::runtime_error("Failed to bind port " + std::to_string(bindPort_));
        }

        if (::listen(serverFd_, 512) < 0)
        {
            ::close(serverFd_);
            serverFd_ = -1;
            throw std::runtime_error("Failed to listen on socket");
        }

        running_.store(true);
        while (running_.load())
        {
            sockaddr_in clientAddr{};
            socklen_t clientLen = sizeof(clientAddr);
            int clientFd = ::accept(serverFd_, reinterpret_cast<sockaddr *>(&clientAddr), &clientLen);
            if (clientFd < 0)
            {
                if (!running_.load())
                {
                    break;
                }
                continue;
            }
            char ipBuf[INET_ADDRSTRLEN] = {0};
            ::inet_ntop(AF_INET, &clientAddr.sin_addr, ipBuf, sizeof(ipBuf));
            std::string peerIp(ipBuf);
            std::thread(&HttpAppFramework::handleClient, this, clientFd, peerIp).detach();
        }
    }

private:
    struct RouteEntry
    {
        std::string pattern;
        HttpMethod method;
        RouteHandler handler;
    };

    static std::string methodText(HttpMethod m)
    {
        switch (m)
        {
            case Get: return "GET";
            case Post: return "POST";
            case Put: return "PUT";
            case Patch: return "PATCH";
            case Delete: return "DELETE";
            case Options: return "OPTIONS";
            default: return "INVALID";
        }
    }

    static std::string statusText(HttpStatusCode code)
    {
        switch (code)
        {
            case k200OK: return "OK";
            case k201Created: return "Created";
            case k204NoContent: return "No Content";
            case k400BadRequest: return "Bad Request";
            case k401Unauthorized: return "Unauthorized";
            case k403Forbidden: return "Forbidden";
            case k404NotFound: return "Not Found";
            case k409Conflict: return "Conflict";
            case k422UnprocessableEntity: return "Unprocessable Entity";
            case k429TooManyRequests: return "Too Many Requests";
            default: return "Internal Server Error";
        }
    }

    static void parseQueryParams(const std::string &query, const HttpRequestPtr &req)
    {
        std::istringstream qss(query);
        std::string pair;
        while (std::getline(qss, pair, '&'))
        {
            auto eq = pair.find('=');
            if (eq != std::string::npos)
            {
                req->setParameter(pair.substr(0, eq), pair.substr(eq + 1));
            }
        }
    }

    void handleClient(int clientFd, std::string peerIp)
    {
        std::string raw;
        char buf[8192];
        ssize_t n = 0;
        size_t headerEnd = std::string::npos;
        size_t contentLength = 0;

        while ((n = ::recv(clientFd, buf, sizeof(buf), 0)) > 0)
        {
            raw.append(buf, static_cast<size_t>(n));
            if (headerEnd == std::string::npos)
            {
                headerEnd = raw.find("\r\n\r\n");
                if (headerEnd != std::string::npos)
                {
                    std::string headerPart = raw.substr(0, headerEnd);
                    std::istringstream hss(headerPart);
                    std::string line;
                    while (std::getline(hss, line))
                    {
                        auto colon = line.find(':');
                        if (colon != std::string::npos)
                        {
                            std::string k = line.substr(0, colon);
                            for (char &c : k)
                            {
                                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                            }
                            if (k == "content-length")
                            {
                                std::string v = line.substr(colon + 1);
                                contentLength = static_cast<size_t>(std::strtoull(v.c_str(), nullptr, 10));
                            }
                        }
                    }
                }
            }
            if (headerEnd != std::string::npos && raw.size() >= headerEnd + 4 + contentLength)
            {
                break;
            }
        }

        if (headerEnd == std::string::npos)
        {
            ::close(clientFd);
            return;
        }

        auto req = std::make_shared<HttpRequest>();
        req->setPeerAddr(std::move(peerIp));

        std::istringstream iss(raw.substr(0, headerEnd));
        std::string methodStr;
        std::string fullUri;
        std::string httpVer;
        iss >> methodStr >> fullUri >> httpVer;

        if (methodStr == "GET") req->setMethod(Get);
        else if (methodStr == "POST") req->setMethod(Post);
        else if (methodStr == "PUT") req->setMethod(Put);
        else if (methodStr == "PATCH") req->setMethod(Patch);
        else if (methodStr == "DELETE") req->setMethod(Delete);
        else if (methodStr == "OPTIONS") req->setMethod(Options);
        else req->setMethod(Invalid);

        auto qpos = fullUri.find('?');
        if (qpos != std::string::npos)
        {
            req->setPath(fullUri.substr(0, qpos));
            parseQueryParams(fullUri.substr(qpos + 1), req);
        }
        else
        {
            req->setPath(fullUri);
        }

        std::string line;
        std::getline(iss, line);
        while (std::getline(iss, line))
        {
            if (!line.empty() && line.back() == '\r')
            {
                line.pop_back();
            }
            auto colon = line.find(':');
            if (colon != std::string::npos)
            {
                std::string k = line.substr(0, colon);
                std::string v = line.substr(colon + 1);
                while (!v.empty() && (v.front() == ' ' || v.front() == '\t'))
                {
                    v.erase(v.begin());
                }
                req->addHeader(std::move(k), std::move(v));
            }
        }

        if (contentLength > 0 && raw.size() >= headerEnd + 4 + contentLength)
        {
            req->setBody(raw.substr(headerEnd + 4, contentLength));
        }

        dispatch(req, [clientFd](const HttpResponsePtr &resp) {
            std::ostringstream oss;
            oss << "HTTP/1.1 " << static_cast<int>(resp->statusCode()) << " "
                << statusText(resp->statusCode()) << "\r\n";
            for (const auto &[k, v] : resp->headers())
            {
                oss << k << ": " << v << "\r\n";
            }
            oss << "Content-Length: " << resp->body().size() << "\r\n";
            oss << "Connection: close\r\n\r\n";
            oss << resp->body();
            std::string out = oss.str();
            (void)::send(clientFd, out.data(), out.size(), 0);
            ::close(clientFd);
        });
    }

    std::string bindIp_{"0.0.0.0"};
    uint16_t bindPort_{8080};
    size_t threadNum_{8};
    int serverFd_{-1};
    std::atomic<bool> running_{false};
    std::mutex mutex_;
    std::vector<RouteEntry> routes_;
};

inline HttpAppFramework &app()
{
    return HttpAppFramework::instance();
}

template <typename T>
class HttpController
{
public:
    virtual ~HttpController() = default;

protected:
    template <typename Func>
    static void registerMethod(Func func, const std::string &pattern, HttpMethod method)
    {
        auto instance = std::make_shared<T>();
        app().registerHandler(
            pattern,
            method,
            [instance, func](const HttpRequestPtr &req, DrogonCallback &&cb) {
                ((*instance).*func)(req, std::move(cb));
            });
    }
};

} // namespace drogon

#define METHOD_LIST_BEGIN \
    static void initPathRouting() \
    {

#define ADD_METHOD_TO(func, pattern, method) \
        registerMethod(&func, pattern, method);

#define METHOD_LIST_END \
    }

#endif
