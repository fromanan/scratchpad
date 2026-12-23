#include "lang.h"
#include "en.h"

const LangStrings &GetLangStrings()
{
    return g_langEN;
}

std::wstring FormatLang(const std::wstring &format, std::initializer_list<std::wstring> values)
{
    std::wstring result;
    result.reserve(format.size());
    for (size_t i = 0; i < format.size(); ++i)
    {
        const wchar_t c = format[i];
        if (c == L'%' && i + 1 < format.size())
        {
            const wchar_t next = format[i + 1];
            if (next == L'%')
            {
                result += L'%';
                ++i;
                continue;
            }
            if (next >= L'1' && next <= L'9')
            {
                const size_t index = static_cast<size_t>(next - L'1');
                if (index < values.size())
                    result += *(values.begin() + index);
                ++i;
                continue;
            }
        }
        result += c;
    }
    return result;
}
