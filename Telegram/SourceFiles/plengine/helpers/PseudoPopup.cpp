#include "PseudoPopup.h"
#include "ui/widgets/menu/menu_action.h"

#include <QAction>

namespace {

using PopupActions = std::vector<not_null<QAction*>>;

constexpr auto kActions = "plePopupActions";
constexpr auto kAction = "plePopupAction";

not_null<QAction*> ActionForItem(not_null<Ui::Menu::ItemBase*> item)
{
    if (const auto action = item->findChild<QAction*>(kAction, Qt::FindDirectChildrenOnly)) {
        return action;
    }
    const auto action = new QAction(item->text(), item);
    action->setObjectName(kAction);
    action->setSeparator(item->isSeparator());
    action->setEnabled(item->isEnabled());
    action->setCheckable(item->isCheckable());
    action->setChecked(item->isChecked());
    QObject::connect(action, &QAction::changed, item, [=] {
        item->setText(action->text());
        item->setEnabled(action->isEnabled());
        item->setCheckable(action->isCheckable());
        item->setChecked(action->isChecked());
    });
    QObject::connect(action, &QAction::triggered, item, [=] {
        if (item->isCheckable()) {
            item->setChecked(!action->isChecked());
        }
        item->trigger();
    });
    return action;
}

} // namespace

Ui::PseudoPopup::PseudoPopup(Ui::PopupMenu* menu)
    : _menu(menu)
{
}

not_null<QAction*> Ui::PseudoPopup::addAction(const std::string text, Fn<void()> callback, const style::icon* icon, const style::icon* iconOver)
{
    const auto menu = _menu->menu();
    const auto action = new QAction(QString::fromStdString(text), menu);
    action->setObjectName(kAction);
    auto item = base::make_unique_q<Ui::Menu::ImportedAction>(menu, menu->st(), action);
    action->setParent(item.get());
    item->setIcon(icon, iconOver);
    if (callback) {
        QObject::connect(action, &QAction::triggered, action, std::move(callback), Qt::QueuedConnection);
    }
    _menu->addAction(std::move(item));
    if (const auto list = _menu->property(kActions).value<PopupActions*>()) {
        list->push_back(action);
    }
    return action;
}

not_null<QAction*> Ui::PseudoPopup::addSeparator(const style::MenuSeparator* st)
{
    const auto action = ActionForItem(_menu->addSeparator(st));
    if (const auto list = _menu->property(kActions).value<PopupActions*>()) {
        list->push_back(action);
    }
    return action;
}

void Ui::PseudoPopup::removeAction(int position)
{
    _menu->removeAction(position);
    if (_menu->property(kActions).isValid()) {
        (void)actions();
    }
}

void Ui::PseudoPopup::clearActions()
{
    _menu->clearActions();
    if (const auto list = _menu->property(kActions).value<PopupActions*>()) {
        list->clear();
    }
}

const std::vector<not_null<QAction*>>& Ui::PseudoPopup::actions() const
{
    auto result = _menu->property(kActions).value<PopupActions*>();
    if (!result) {
        result = _menu->lifetime().make_state<PopupActions>();
        _menu->setProperty(kActions, QVariant::fromValue(result));
    }
    result->clear();
    for (const auto &item : _menu->items()) {
        result->push_back(ActionForItem(item.get()));
    }
    return *result;
}

void Ui::PseudoPopup::checkSubmenuShow()
{
    _menu->checkSubmenuShow();
}

void Ui::PseudoPopup::deleteOnHide(bool del)
{
    _menu->deleteOnHide(del);
}

void Ui::PseudoPopup::popup(const QPoint& p)
{
    _menu->popup(p);
}

bool Ui::PseudoPopup::prepareGeometryFor(const QPoint& p)
{
    return _menu->prepareGeometryFor(p);
}

void Ui::PseudoPopup::popupPrepared()
{
    _menu->popupPrepared();
}

void Ui::PseudoPopup::hideMenu(bool fast)
{
    _menu->hideMenu(fast);
}

void Ui::PseudoPopup::setTopShift(int topShift)
{
    _menu->setTopShift(topShift);
}

void Ui::PseudoPopup::setForceWidth(int forceWidth)
{
    _menu->setForceWidth(forceWidth);
}

void Ui::PseudoPopup::setForcedOrigin(PanelAnimation::Origin origin)
{
    _menu->setForcedOrigin(origin);
}

void Ui::PseudoPopup::setForcedVerticalOrigin(Ui::PopupMenu::VerticalOrigin origin)
{
    _menu->setForcedVerticalOrigin(origin);
}

void Ui::PseudoPopup::setAdditionalMenuPadding(QMargins padding, QMargins margins)
{
    _menu->setAdditionalMenuPadding(padding, margins);
}

QMargins Ui::PseudoPopup::additionalMenuPadding() const
{
    return _menu->additionalMenuPadding();
}

QMargins Ui::PseudoPopup::additionalMenuMargins() const
{
    return _menu->additionalMenuMargins();
}

QMargins Ui::PseudoPopup::preparedPadding() const
{
    return _menu->preparedPadding();
}

QMargins Ui::PseudoPopup::preparedMargins() const
{
    return _menu->preparedMargins();
}

bool Ui::PseudoPopup::useTransparency() const
{
    return _menu->useTransparency();
}

int Ui::PseudoPopup::scrollTop() const
{
    return _menu->scrollTop();
}

rpl::producer<int> Ui::PseudoPopup::scrollTopValue() const
{
    return _menu->scrollTopValue();
}
