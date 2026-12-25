#pragma once
#include <cstdint>
#include <QApplication>
#include <QProxyStyle>
#include <QStyle>
#include <QStyleOption>
#include <QPainter>
#include <QWidget>
#include <QPixmap>
#include <QIcon>
#include <QFontMetrics>
#include <QSizePolicy>
#include <QPalette>
#include "ui/rp_widget.h"

#ifdef AYUPLUGIN
#define EXTERN_DLL_EXPORT extern "C" __declspec(dllexport)
#endif

/*
Emil Kh, AKA Pomorgite - t.me/Pomorgite // pmrgt.com
AyuGram Plugin engine, 2026 // t.me/ayuplugg
Follows GNU GPL v3 and Telegram Desktop licensing.
*/

class PluginStylist { 
public:
    virtual void drawComplexControl(QStyle::ComplexControl control, const QStyleOptionComplex* option, QPainter* painter, const QWidget* widget = nullptr) = 0;
    virtual void  drawControl(QStyle::ControlElement element, const QStyleOption* option, QPainter* painter, const QWidget* widget = nullptr) = 0;
    virtual void  drawItemPixmap(QPainter* painter, const QRect& rect, int alignment, const QPixmap& pixmap) = 0;
    virtual void  drawItemText(QPainter* painter, const QRect& rect, int flags, const QPalette& pal, bool enabled, const QString& text, QPalette::ColorRole textRole = QPalette::NoRole) = 0;
    virtual void  drawPrimitive(QStyle::PrimitiveElement element, const QStyleOption* option, QPainter* painter, const QWidget* widget = nullptr) = 0;
    virtual QPixmap generatedIconPixmap(QIcon::Mode iconMode, const QPixmap& pixmap, const QStyleOption* opt) = 0;
    virtual QStyle::SubControl hitTestComplexControl(QStyle::ComplexControl control, const QStyleOptionComplex* option, const QPoint& pos, const QWidget* widget = nullptr) = 0;
    virtual QRect itemPixmapRect(const QRect& r, int flags, const QPixmap& pixmap) = 0;
    virtual QRect itemTextRect(const QFontMetrics& fm, const QRect& r, int flags, bool enabled, const QString& text) = 0;
    virtual int layoutSpacing(QSizePolicy::ControlType control1, QSizePolicy::ControlType control2, Qt::Orientation orientation, const QStyleOption* option = nullptr, const QWidget* widget = nullptr) = 0;
    virtual int pixelMetric(QStyle::PixelMetric metric, const QStyleOption* option = nullptr, const QWidget* widget = nullptr) = 0;
    virtual void polish(QApplication* app) =0;
    virtual void polish(QPalette& pal) =0;
    virtual void polish(QWidget* widget) =0;
    virtual QSize sizeFromContents(QStyle::ContentsType type, const QStyleOption* option, const QSize& size, const QWidget* widget) = 0;
    virtual QIcon standardIcon(QStyle::StandardPixmap standardIcon, const QStyleOption* option = nullptr, const QWidget* widget = nullptr) = 0;
    virtual QPalette standardPalette() = 0;
    virtual QPixmap standardPixmap(QStyle::StandardPixmap standardPixmap, const QStyleOption* opt, const QWidget* widget = nullptr) = 0;
    virtual int styleHint(QStyle::StyleHint hint, const QStyleOption* option = nullptr, const QWidget* widget = nullptr, QStyleHintReturn* returnData = nullptr) = 0;
    virtual QRect subControlRect(QStyle::ComplexControl cc, const QStyleOptionComplex* option, QStyle::SubControl sc, const QWidget* widget) = 0;
    virtual QRect subElementRect(QStyle::SubElement element, const QStyleOption* option, const QWidget* widget) = 0;
    virtual void unpolish(QApplication* app) =0;
    virtual void unpolish(QWidget* widget) =0;

};


enum EventState
{
    Default,
    False,
    True,
    StopAndReturnTrue,
    StopAndReturnFalse,
    StopAndReturnDefault,
};

typedef PluginStylist* (*InternalPluginStyles)();
typedef EventState(*PluginEventHandler)(Ui::RpWidget* widget, QEvent* event);