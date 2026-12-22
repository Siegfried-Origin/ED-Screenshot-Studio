#include <io/Http.h>

#include <stdexcept>

#ifdef WIN32
#include <windows.h>
#include <winhttp.h>
#endif


#ifdef WIN32

namespace {

constexpr size_t MAX_BODY_SIZE = 1024 * 1024;

// In ms
constexpr int CONNECTION_TIMEOUT = 5000;
constexpr int ANSWER_TIMEOUT = 10000;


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

io::HttpResponse io::httpGet(const std::string&, const std::string&)
{
    throw std::runtime_error("The network is only supported on Windows");
}

#endif
