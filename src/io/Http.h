#pragma once

#include <string>


namespace io
{
    struct HttpResponse
    {
        int status = 0;     // 200, 404...
        std::string body;
    };

    // Downloads a small text, up to 1 MB, and blocks until it is received or
    // for a few seconds without an answer. An exception is thrown when the
    // server cannot be reached, not when it answers with an error status.
    HttpResponse httpGet(const std::string& url, const std::string& userAgent);
}
