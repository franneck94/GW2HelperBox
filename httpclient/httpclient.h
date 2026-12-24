#ifndef HTTPCLIENT_H
#define HTTPCLIENT_H

#include <functional>
#include <future>
#include <mutex>
#include <string>
#include <string_view>

namespace HTTPClient
{
    void Initialize();

    std::future<std::string> GetRequestAsync(const std::wstring &wUrl);
    void GetRequestAsync(const std::wstring &wUrl, std::function<void(const std::string &)> callback);
    void Shutdown();

    /* For names in an URL, the text has to be UTF-8. */
    std::string EncodeUrl(std::string_view text);
} // namespace HTTPClient

#endif
