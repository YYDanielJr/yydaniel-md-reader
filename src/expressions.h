#pragma once

#include <QList>
#include <QString>

// Values form part of the C ABI in native/src/lib.rs.
enum class ExpressionKind { Inline = 0, Display = 1, Mermaid = 2 };

struct Expression {
    ExpressionKind kind;
    QString body;
    QString fallback;
    int start = 0, end = 0, bodyStart = 0;
};

struct ParsedMarkdown {
    QString markdown;
    QList<Expression> expressions;
    char16_t marker = 0xe000;
};

ParsedMarkdown extractExpressions(const QString &source);
