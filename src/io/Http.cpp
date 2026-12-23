#include <io/Http.h>

#include <memory>
#include <stdexcept>
#include <string>

#ifdef WIN32
#include <windows.h>
#include <winhttp.h>
#else
#include <curl/curl.h>
#include <dlfcn.h>
#endif


namespace {

constexpr size_t MAX_BODY_SIZE = 1024 * 1024;

// In ms
constexpr int CONNECTION_TIMEOUT = 5000;
constexpr int ANSWER_TIMEOUT = 10000;

} // namespace


#ifdef WIN32

namespace {

struct InternetHandle
{
    const HINTERNET handle;

    InternetHandle(HINTERNET handle)
        : handle(handle)
    {
        if (handle == nullptr) {
            throw std::runtime_error("Failed to connect to the server");
        }
    }

    ~InternetHandle() { WinHttpCloseHandle(handle); }

    InternetHandle(const InternetHandle&) = delete;
    InternetHandle& operator=(const InternetHandle&) = delete;

    operator HINTERNET() const { return handle; }
};


void check(BOOL success)
{
    if (!success) {
        throw std::runtime_error("No answer from the server (error " + std::to_string(GetLastError()) + ")");
    }
}

} // namespace


io::HttpResponse io::httpGet(const std::string& url, const std::string& userAgent)
{
    // ASCII only
    const std::wstring wideUrl(url.begin(), url.end());
    const std::wstring wideUserAgent(userAgent.begin(), userAgent.end());

    // The lengths ask for pointers in the URL, which are not null terminated.
    URL_COMPONENTS components = { sizeof(URL_COMPONENTS) };
    components.dwHostNameLength = (DWORD)-1;
    components.dwUrlPathLength = (DWORD)-1;
    components.dwExtraInfoLength = (DWORD)-1;

    check(WinHttpCrackUrl(wideUrl.c_str(), 0, 0, &components));

    const std::wstring host(components.lpszHostName, components.dwHostNameLength);
    const std::wstring path(components.lpszUrlPath, components.dwUrlPathLength + components.dwExtraInfoLength);
    const DWORD flags = (components.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;

    const InternetHandle session(WinHttpOpen(
        wideUserAgent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0
    ));

    check(WinHttpSetTimeouts(session, CONNECTION_TIMEOUT, CONNECTION_TIMEOUT, CONNECTION_TIMEOUT, ANSWER_TIMEOUT));

    const InternetHandle connection(WinHttpConnect(session, host.c_str(), components.nPort, 0));

    const InternetHandle request(WinHttpOpenRequest(
        connection, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags
    ));

    check(WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0));
    check(WinHttpReceiveResponse(request, nullptr));

    DWORD status = 0;
    DWORD statusSize = sizeof(status);

    check(WinHttpQueryHeaders(
        request,
        WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX
    ));

    HttpResponse response;
    response.status = (int)status;

    char buffer[8192];
    DWORD size = 0;

    do {
        check(WinHttpReadData(request, buffer, sizeof(buffer), &size));
        response.body.append(buffer, size);

        if (response.body.size() > MAX_BODY_SIZE) {
            throw std::runtime_error("The answer of the server is too large");
        }
    } while (size > 0);

    return response;
}

#else

namespace {

// The libcurl of the system, which knows where its certificates are. It is
// loaded when it is needed: the application also runs without it.
struct CurlLibrary
{
    void* const library = dlopen("libcurl.so.4", RTLD_NOW | RTLD_LOCAL);

    decltype(&curl_easy_init) easyInit = nullptr;
    decltype(&curl_easy_setopt) easySetopt = nullptr;
    decltype(&curl_easy_perform) easyPerform = nullptr;
    decltype(&curl_easy_getinfo) easyGetinfo = nullptr;
    decltype(&curl_easy_strerror) easyStrerror = nullptr;
    decltype(&curl_easy_cleanup) easyCleanup = nullptr;

    CurlLibrary()
    {
        if (!library) {
            throw std::runtime_error("libcurl is not installed");
        }

        load(easyInit, "curl_easy_init");
        load(easySetopt, "curl_easy_setopt");
        load(easyPerform, "curl_easy_perform");
        load(easyGetinfo, "curl_easy_getinfo");
        load(easyStrerror, "curl_easy_strerror");
        load(easyCleanup, "curl_easy_cleanup");
    }

    // Never unloaded: the libraries it uses may not support it.

private:
    template<typename Function>
    void load(Function& function, const char* name)
    {
        function = reinterpret_cast<Function>(dlsym(library, name));

        if (!function) {
            throw std::runtime_error(std::string("Not found in libcurl: ") + name);
        }
    }
};


// Returning less than the size received stops the download.
size_t appendToBody(char* data, size_t, size_t size, void* userData)
{
    std::string& body = *static_cast<std::string*>(userData);

    if (body.size() + size > MAX_BODY_SIZE) {
        return 0;
    }

    body.append(data, size);

    return size;
}

} // namespace


io::HttpResponse io::httpGet(const std::string& url, const std::string& userAgent)
{
    static const CurlLibrary curl;

    const std::unique_ptr<CURL, decltype(curl.easyCleanup)> request(curl.easyInit(), curl.easyCleanup);

    if (!request) {
        throw std::runtime_error("Failed to connect to the server");
    }

    HttpResponse response;

    curl.easySetopt(request.get(), CURLOPT_URL, url.c_str());
    curl.easySetopt(request.get(), CURLOPT_USERAGENT, userAgent.c_str());
    curl.easySetopt(request.get(), CURLOPT_FOLLOWLOCATION, 1L);
    curl.easySetopt(request.get(), CURLOPT_WRITEFUNCTION, appendToBody);
    curl.easySetopt(request.get(), CURLOPT_WRITEDATA, &response.body);

    // No signal: this is not called from the main thread.
    curl.easySetopt(request.get(), CURLOPT_NOSIGNAL, 1L);
    curl.easySetopt(request.get(), CURLOPT_CONNECTTIMEOUT_MS, (long)CONNECTION_TIMEOUT);

    // Without an answer, or when it stops: less than 1 byte per second
    curl.easySetopt(request.get(), CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl.easySetopt(request.get(), CURLOPT_LOW_SPEED_TIME, (long)ANSWER_TIMEOUT / 1000);

    const CURLcode result = curl.easyPerform(request.get());

    if (result == CURLE_WRITE_ERROR) {
        throw std::runtime_error("The answer of the server is too large");
    }

    if (result != CURLE_OK) {
        throw std::runtime_error(std::string("No answer from the server: ") + curl.easyStrerror(result));
    }

    long status = 0;
    curl.easyGetinfo(request.get(), CURLINFO_RESPONSE_CODE, &status);
    response.status = (int)status;

    return response;
}

#endif
