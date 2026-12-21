#ifndef ANDROIDVECTORRENDERER_H
#define ANDROIDVECTORRENDERER_H

#include "resourceresolver.h"
#include <QBrush>
#include <QDomElement>
#include <QPainterPath>
#include <QImage>

class AndroidVectorRenderer
{
public:
    static QPainterPath parsePath(const QString &pathData);
    static QImage render(const ResourceResolver &resolver, const QString &filePath, const QSize &size, Icon::Type type = Icon::Unknown);
    static QImage render(const ResourceResolver &resolver, const QDomElement &root, const QSize &size, Icon::Type type = Icon::Unknown);

private:
    struct Parser {
        QString data;
        qsizetype pos = 0;
        QPointF current;
        QPointF subpathStart;
        QPointF lastControl;
        QChar previousCommand;
        QPainterPath path;

        explicit Parser(const QString &pathData);
        QPainterPath parse();
        bool hasMore() const;
        void skipSeparators();
        bool nextIsCommand();
        QChar readCommand();
        bool readNumber(qreal *value);
    };

    struct Context {
        const ResourceResolver &resolver;
        Icon::Type type;
    };

    static void renderNode(const Context &context, QPainter *painter, const QDomElement &node);
    static void renderGroup(const Context &context, QPainter *painter, const QDomElement &node);
    static void renderPath(const Context &context, QPainter *painter, const QDomElement &node);
    static QBrush resolveBrush(const Context &context, const QDomElement &node, const QString &name);
    static QBrush gradientBrush(const Context &context, const QDomElement &root);
    static QColor resolveColor(const Context &context, const QString &value);
    static void applyTint(QImage &image, const QColor &color, const QString &mode);
    static qreal numberAttr(const QDomElement &node, const QString &name, qreal fallback = 0);
    static QString stringAttr(const QDomElement &node, const QString &name);
    static void arcTo(Parser *parser, const QPointF &from, qreal rx, qreal ry, qreal rotation, bool largeArc, bool sweep, const QPointF &to);
};

#endif // ANDROIDVECTORRENDERER_H
