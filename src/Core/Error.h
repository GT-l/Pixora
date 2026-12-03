#pragma once

#include <QString>

namespace pixora {

// 轻量错误结果：所有 C++ 模块统一返回，UI 只展示 error.message。
class Error {
public:
    Error() = default;
    explicit Error(QString message, QString code = QStringLiteral("unknown"))
        : m_message(std::move(message)), m_code(std::move(code)) {}

    bool isNull() const { return m_message.isEmpty(); }
    explicit operator bool() const { return !isNull(); }

    const QString &message() const { return m_message; }
    const QString &code() const { return m_code; }

    static Error ok() { return Error(); }
    static Error io(const QString &detail) { return Error(detail, QStringLiteral("io")); }
    static Error db(const QString &detail) { return Error(detail, QStringLiteral("database")); }
    static Error decode(const QString &detail) { return Error(detail, QStringLiteral("decode")); }

private:
    QString m_message;
    QString m_code;
};

template <typename T>
struct Result {
    T value{};
    Error error;

    bool ok() const { return error.isNull(); }
    explicit operator bool() const { return ok(); }
};

} // namespace pixora
