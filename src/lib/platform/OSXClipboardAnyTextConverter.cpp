#include "platform/OSXClipboardAnyTextConverter.h"

namespace qvkvm {

OSXClipboardAnyTextConverter::OSXClipboardAnyTextConverter()
{
    // do nothing
}

OSXClipboardAnyTextConverter::~OSXClipboardAnyTextConverter()
{
    // do nothing
}

IClipboard::EFormat
OSXClipboardAnyTextConverter::getFormat() const
{
    return IClipboard::kText;
}

std::string OSXClipboardAnyTextConverter::fromIClipboard(const std::string& data) const
{
    // macOS uses \n line ends like the clipboard data.  they were turned
    // into \r, the line end of the classic Mac OS, which apps such as
    // terminals and code editors don't take as a line end.
    return doFromIClipboard(data);
}

std::string OSXClipboardAnyTextConverter::toIClipboard(const std::string& data) const
{
    // convert text then newlines
    return convertLinefeedToUnix(doToIClipboard(data));
}

std::string OSXClipboardAnyTextConverter::convertLinefeedToUnix(const std::string& src)
{
    // \r\n and a lone \r become \n.  each \r became a \n, which doubled
    // the line ends of \r\n text.
    if (src.find('\r') == std::string::npos) {
        return src;
    }
    std::string dst;
    dst.reserve(src.size());
    for (std::size_t i = 0; i < src.size(); ++i) {
        if (src[i] != '\r') {
            dst += src[i];
        }
        else if (i + 1 == src.size() || src[i + 1] != '\n') {
            dst += '\n';
        }
    }
    return dst;
}

std::string OSXClipboardAnyTextConverter::convertString(const std::string& data,
                                                        CFStringEncoding fromEncoding,
                                                        CFStringEncoding toEncoding)
{
    if (data.empty()) {
        return {};
    }

    // by size: the data may contain nul characters, and isn't nul terminated
    CFStringRef stringRef = CFStringCreateWithBytes(kCFAllocatorDefault,
                                reinterpret_cast<const UInt8*>(data.data()),
                                static_cast<CFIndex>(data.size()), fromEncoding, false);
    if (stringRef == nullptr) {
        return {};
    }

    // characters the encoding doesn't have become '?' instead of ending the
    // text there
    CFRange entireString = CFRangeMake(0, CFStringGetLength(stringRef));
    CFIndex buffSize = 0;
    CFStringGetBytes(stringRef, entireString, toEncoding, '?', false, nullptr, 0, &buffSize);

    std::string result(static_cast<std::size_t>(buffSize), '\0');
    if (buffSize > 0) {
        CFStringGetBytes(stringRef, entireString, toEncoding, '?', false,
                         reinterpret_cast<UInt8*>(&result[0]), buffSize, nullptr);
    }

    CFRelease(stringRef);
    return result;
}

} // namespace qvkvm
