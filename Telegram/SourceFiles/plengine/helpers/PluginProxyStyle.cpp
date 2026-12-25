/*
Emil Kh, AKA Pomorgite - t.me/Pomorgite // pmrgt.com
AyuGram Plugin engine, 2026
Follows GNU GPL v3 and Telegram Desktop licensing.
*/

#include "PluginProxyStyle.h"
#include <stdexcept>
#include <ExternSharedVariables.h>
#include "plengine/logger/logger.h"

void PluginProxyStyle::drawComplexControl(QStyle::ComplexControl control, const QStyleOptionComplex* option, QPainter* painter, const QWidget* widget) const
{
    QProxyStyle::drawComplexControl(control, option, painter, widget);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        FoF->drawComplexControl(control, option, painter, widget);
    }
}

void PluginProxyStyle::drawControl(QStyle::ControlElement element, const QStyleOption* option, QPainter* painter, const QWidget* widget) const
{
    QProxyStyle::drawControl(element, option, painter, widget);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        FoF->drawControl(element, option, painter, widget);
    }
}

void PluginProxyStyle::drawItemPixmap(QPainter* painter, const QRect& rect, int alignment, const QPixmap& pixmap) const
{
    QProxyStyle::drawItemPixmap(painter, rect, alignment, pixmap);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        FoF->drawItemPixmap(painter, rect, alignment, pixmap);
    }
}

void PluginProxyStyle::drawItemText(QPainter* painter, const QRect& rect, int flags, const QPalette& pal, bool enabled, const QString& text, QPalette::ColorRole textRole) const
{
    QProxyStyle::drawItemText(painter, rect, flags, pal, enabled, text, textRole);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        FoF->drawItemText(painter, rect, flags, pal, enabled, text, textRole);
    }
}

void PluginProxyStyle::drawPrimitive(QStyle::PrimitiveElement element, const QStyleOption* option, QPainter* painter, const QWidget* widget) const
{
    QProxyStyle::drawPrimitive(element, option, painter, widget);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        FoF->drawPrimitive(element, option, painter, widget);
    }
}

QPixmap PluginProxyStyle::generatedIconPixmap(QIcon::Mode iconMode, const QPixmap& pixmap, const QStyleOption* opt) const
{
    QPixmap result = QProxyStyle::generatedIconPixmap(iconMode, pixmap, opt);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        QPixmap res = FoF->generatedIconPixmap(iconMode, result, opt);
        if (res.isNull())
            continue;
        result = res;
    }
    return result;
}

QStyle::SubControl PluginProxyStyle::hitTestComplexControl(QStyle::ComplexControl control, const QStyleOptionComplex* option, const QPoint& pos, const QWidget* widget) const
{
    QStyle::SubControl result = QProxyStyle::hitTestComplexControl(control, option, pos, widget);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        QStyle::SubControl res = FoF->hitTestComplexControl(control, option, pos, widget);
        if (res == QStyle::SC_None)
            continue;
        result = res;
    }
    return result;
}

QRect PluginProxyStyle::itemPixmapRect(const QRect& r, int flags, const QPixmap& pixmap) const
{
    QRect result = QProxyStyle::itemPixmapRect(r, flags, pixmap);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        QRect res = FoF->itemPixmapRect(r, flags, pixmap);
        if (res == QRect{})
            continue;
        result = res;
    }
    return result;
}

QRect PluginProxyStyle::itemTextRect(const QFontMetrics& fm, const QRect& r, int flags, bool enabled, const QString& text) const
{
    QRect result = QProxyStyle::itemTextRect(fm, r, flags, enabled, text);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        QRect res = FoF->itemTextRect(fm, r, flags, enabled, text);
        if (res == QRect{})
            continue;
        result = res;
    }
    return result;
}

int PluginProxyStyle::layoutSpacing(QSizePolicy::ControlType control1, QSizePolicy::ControlType control2, Qt::Orientation orientation, const QStyleOption* option, const QWidget* widget) const
{
    int result = QProxyStyle::layoutSpacing(control1, control2, orientation, option, widget);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        int res = FoF->layoutSpacing(control1, control2, orientation, option, widget);
        if (res == -1)
            continue;
        result = res;
    }
    return result;
}

int PluginProxyStyle::pixelMetric(QStyle::PixelMetric metric, const QStyleOption* option, const QWidget* widget) const
{
    int result = QProxyStyle::pixelMetric(metric, option, widget);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        int res = FoF->pixelMetric(metric, option, widget);
        if (res == 0)
            continue;
        result = res;
    }
    return result;
}

void PluginProxyStyle::polish(QApplication* app)
{
    QProxyStyle::polish(app);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        FoF->polish(app);
    }
}

void PluginProxyStyle::polish(QPalette& pal)
{
    QProxyStyle::polish(pal);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        FoF->polish(pal);
    }
}

void PluginProxyStyle::polish(QWidget* widget)
{
    QProxyStyle::polish(widget);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        FoF->polish(widget);
    }
}

QSize PluginProxyStyle::sizeFromContents(QStyle::ContentsType type, const QStyleOption* option, const QSize& size, const QWidget* widget) const
{
    QSize result = QProxyStyle::sizeFromContents(type, option, size, widget);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        QSize res = FoF->sizeFromContents(type, option, result, widget);
        if (res == size)
            continue;
        result = res;
    }
    return result;
}

QIcon PluginProxyStyle::standardIcon(QStyle::StandardPixmap standardIcon, const QStyleOption* option, const QWidget* widget) const
{
    QIcon result = QProxyStyle::standardIcon(standardIcon, option, widget);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        QIcon res = FoF->standardIcon(standardIcon, option, widget);
        if (res.isNull())
            continue;
        result = res;
    }
    return result;
}

QPalette PluginProxyStyle::standardPalette() const
{
    QPalette result = QProxyStyle::standardPalette();
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        QPalette res = FoF->standardPalette();
        if (res == QPalette{})
            continue;
        result = res;
    }
    return result;
}

QPixmap PluginProxyStyle::standardPixmap(QStyle::StandardPixmap standardPixmap, const QStyleOption* opt, const QWidget* widget) const
{
    QPixmap result = QProxyStyle::standardPixmap(standardPixmap, opt, widget);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        QPixmap res = FoF->standardPixmap(standardPixmap, opt, widget);
        if (res.isNull())
            continue;
        result = res;
    }
    return result;
}

int PluginProxyStyle::styleHint(QStyle::StyleHint hint, const QStyleOption* option, const QWidget* widget, QStyleHintReturn* returnData) const
{
    int result = QProxyStyle::styleHint(hint, option, widget, returnData);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        int res = FoF->styleHint(hint, option, widget, returnData);
        if (res == 0)
            continue;
        result = res;
    }
    return result;
}

QRect PluginProxyStyle::subControlRect(QStyle::ComplexControl cc, const QStyleOptionComplex* option, QStyle::SubControl sc, const QWidget* widget) const
{
    QRect result = QProxyStyle::subControlRect(cc, option, sc, widget);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        QRect res = FoF->subControlRect(cc, option, sc, widget);
        if (res == QRect{})
            continue;
        result = res;
    }
    return result;
}

QRect PluginProxyStyle::subElementRect(QStyle::SubElement element, const QStyleOption* option, const QWidget* widget) const
{
    QRect result = QProxyStyle::subElementRect(element, option, widget);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        QRect res = FoF->subElementRect(element, option, widget);
        if (res == QRect{})
            continue;
        result = res;
    }
    return result;
}

void PluginProxyStyle::unpolish(QApplication* app)
{
    QProxyStyle::unpolish(app);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        FoF->unpolish(app);
    }
}

void PluginProxyStyle::unpolish(QWidget* widget)
{
    QProxyStyle::unpolish(widget);
    for (size_t i = 0; i < ClassesOnStyle.size(); i++) {
        PluginStylist* FoF = ClassesOnStyle.at(i);
        FoF->unpolish(widget);
    }
}