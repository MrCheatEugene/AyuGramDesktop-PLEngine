// This file is part of Desktop App Toolkit,
// a set of libraries for developing nice desktop applications.
//
// For license and copyright information please follow this link:
// https://github.com/desktop-app/legal/blob/master/LEGAL
//
/*
Emil Kh, AKA Pomorgite - t.me/Pomorgite // pmrgt.com
AyuGram Plugin engine, 2026
Follows GNU GPL v3 and Telegram Desktop licensing.
*/

#pragma once

#include "styles/style_widgets.h"
#include "ui/widgets/menu/menu.h"
#include "ui/effects/animations.h"
#include "ui/effects/panel_animation.h"
#include "ui/widgets/shadow.h"
#include "ui/round_rect.h"
#include "ui/rp_widget.h"
#include "base/object_ptr.h"
#include "ui\widgets\popup_menu.h"
#include "base/unique_qptr.h"

namespace Ui {
	class __declspec(dllexport) PseudoPopup {
	public:
		Ui::PopupMenu* _menu;
		PseudoPopup(Ui::PopupMenu* menu);

		not_null<QAction*> addAction(base::unique_qptr<Menu::ItemBase> widget);
		not_null<QAction*> addAction(
			const std::string text,
			Fn<void()> callback,
			const style::icon* icon = nullptr,
			const style::icon* iconOver = nullptr);
		not_null<QAction*> addAction(
			const QString& text,
			std::unique_ptr<PseudoPopup> submenu,
			const style::icon* icon = nullptr,
			const style::icon* iconOver = nullptr);
		not_null<QAction*> addSeparator(
			const style::MenuSeparator* st = nullptr);
		not_null<QAction*> insertAction(
			int position,
			base::unique_qptr<Menu::ItemBase> widget);
		void removeAction(int position);
		void clearActions();

		[[nodiscard]] const std::vector<not_null<QAction*>>& actions() const;
		void checkSubmenuShow();
		bool empty() const;

		void deleteOnHide(bool del);
		void popup(const QPoint& p);
		[[nodiscard]] static QPoint ConstrainToParentScreen(
			not_null<PseudoPopup*> menu,
			QPoint globalPos);
		bool prepareGeometryFor(const QPoint& p);
		void popupPrepared();
		void hideMenu(bool fast = false);
		void setTopShift(int topShift);
		void setForceWidth(int forceWidth);
		void setForcedOrigin(PanelAnimation::Origin origin);
		void setForcedVerticalOrigin(Ui::PopupMenu::VerticalOrigin origin);
		void setAdditionalMenuPadding(QMargins padding, QMargins margins);
		[[nodiscard]] QMargins additionalMenuPadding() const;
		[[nodiscard]] QMargins additionalMenuMargins() const;

		[[nodiscard]] PanelAnimation::Origin preparedOrigin() const;
		[[nodiscard]] QMargins preparedPadding() const;
		[[nodiscard]] QMargins preparedMargins() const;
		[[nodiscard]] bool useTransparency() const;

		[[nodiscard]] int scrollTop() const;
		[[nodiscard]] rpl::producer<int> scrollTopValue() const;
	};

} // namespace Ui
