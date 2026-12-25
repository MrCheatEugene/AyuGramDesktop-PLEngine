/*

Emil Kh, AKA Pomorgite - t.me/Pomorgite // pmrgt.com
AyuGram Plugin engine, 2026 // t.me/ayuplugg
Follows GNU GPL v3 and Telegram Desktop licensing.

The code below was written fully by a generative AI model. 
Most of PLEngine code is written by a human being, yet sometimes
some research has to be done, or some parts to be writen by someome else.
This one was written for PLEngine to be released before New Year.

If someone can make it better, please submit a Pull Request, It'll be reviewed, 
and your contribution will help a lot.
*/

#include "plengine/PythonUi.h"

#include "ayu/ui/settings/ayu_builder.h"
#include "plengine/logger/logger.h"
#include "plengine/settings/settings_plugins.h"
#include "styles/palette.h"
#include "styles/style_basic.h"
#include "styles/style_settings.h"
#include "ui/accessible/ui_accessible_item.h"
#include "ui/wrap/vertical_layout.h"

#include <QtCore/QPointer>
#include <QtCore/QScopeGuard>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtGui/QAccessible>
#include <QtGui/QCursor>
#include <QtGui/QFontMetrics>
#include <QtGui/QPainter>
#include <QtWidgets/QApplication>
#include <pybind11/functional.h>
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include <algorithm>
#include <array>
#include <optional>
#include <type_traits>

namespace PLE {
namespace {

namespace py = pybind11;
using SectionBuilder = Settings::Builder::SectionBuilder;
using AyuSectionBuilder = Settings::AyuBuilder::AyuSectionBuilder;

template <typename Builder>
struct Borrowed {
	Builder *value = nullptr;

	Builder &get() const {
		if (!value || QThread::currentThread() != qApp->thread()) {
			throw py::value_error("Builders are only valid inside doDrawGUI");
		}
		return *value;
	}
};

template <typename Result, typename ...Args>
auto GuardCallback(std::function<Result(Args...)> callback) {
	if (!callback) {
		throw py::value_error("Expected a callable");
	}
	return [callback = std::move(callback)](Args ...args) -> Result {
		const auto gil = py::gil_scoped_acquire();
		try {
			return callback(std::forward<Args>(args)...);
		} catch (const std::exception &error) {
			LOG_ERROR("Python plugin UI failed: %s\n", error.what());
			if constexpr (!std::is_void_v<Result>) {
				return Result();
			}
		}
	};
}

template <typename Callback>
void OnGuiThread(Callback callback) {
	if (!qApp) {
		return;
	}
	if (QThread::currentThread() == qApp->thread()) {
		callback();
	} else {
		QMetaObject::invokeMethod(qApp, std::move(callback), Qt::QueuedConnection);
	}
}

class MetricCard final : public Ui::RpWidget {
public:
	MetricCard(QWidget *parent, QString title, QString value, QString subtitle)
	: Ui::RpWidget(parent)
	, _title(std::move(title))
	, _value(std::move(value))
	, _subtitle(std::move(subtitle)) {
	}

	void setValue(QString value) {
		_value = std::move(value);
		update();
	}

protected:
	int resizeGetHeight(int) override {
		return st::normalFont->height * 6;
	}

	void paintEvent(QPaintEvent *) override {
		auto p = QPainter(this);
		p.setRenderHint(QPainter::Antialiasing);
		const auto unit = st::normalFont->height;
		const auto accent = QColor(249, 191, 77);
		const auto bounds = QRectF(rect()).adjusted(1, 1, -1, -1);
		p.setPen(QPen(accent, 1));
		p.setBrush(st::windowBgOver->c);
		p.drawRoundedRect(bounds, unit * .7, unit * .7);

		const auto badge = QRect(unit, 2 * unit, 2 * unit, 2 * unit);
		auto badgeBg = accent;
		badgeBg.setAlpha(45);
		p.setBrush(badgeBg);
		p.setPen(Qt::NoPen);
		p.drawEllipse(badge);
		auto large = st::semiboldFont->f;
		large.setPixelSize(unit * 3 / 2);
		p.setFont(large);
		p.setPen(accent);
		p.drawText(badge, Qt::AlignCenter, QString(QChar(0x2605)));

		const auto left = badge.right() + unit;
		const auto available = width() - left - unit;
		if (available <= 0) {
			return;
		}
		const auto draw = [&](int top, int height, const QString &text) {
			const auto textRect = QRect(left, top, available, height);
			p.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft,
				p.fontMetrics().elidedText(text, Qt::ElideRight, available));
		};
		p.setFont(st::normalFont->f);
		p.setPen(st::windowSubTextFg->c);
		draw(unit, unit, _title);
		p.setFont(large);
		p.setPen(st::windowFg->c);
		draw(2 * unit, 2 * unit, _value);
		p.setFont(st::normalFont->f);
		p.setPen(st::windowSubTextFg->c);
		draw(4 * unit, unit, _subtitle);
	}

private:
	QString _title;
	QString _value;
	QString _subtitle;
};

std::function<void(std::string)> AddMetric(
		SectionBuilder &builder,
		const std::string &title,
		const std::string &value,
		const std::string &subtitle) {
	const auto card = QPointer<MetricCard>(static_cast<MetricCard*>(builder.add(
		[&](const Settings::Builder::WidgetContext &ctx) {
			const auto margin = st::normalFont->height;
			return SectionBuilder::WidgetToAdd{
				.widget = object_ptr<MetricCard>(
					ctx.container.get(),
					QString::fromStdString(title),
					QString::fromStdString(value),
					QString::fromStdString(subtitle)),
				.margin = QMargins(margin, 0, margin, margin / 2),
				.align = style::al_justify,
			};
		})));
	return [card](const std::string &text) {
		OnGuiThread([card, value = QString::fromStdString(text)] {
			if (card) {
				card->setValue(value);
			}
		});
	};
}

class OutlineLayer final : public QWidget {
public:
	explicit OutlineLayer(QWidget *parent) : QWidget(parent) {
		setAttribute(Qt::WA_TransparentForMouseEvents);
		setFocusPolicy(Qt::NoFocus);
	}

	void highlight(QRect bounds, QString name, QColor color) {
		if (_bounds != bounds || _targetName != name || _color != color) {
			const auto oldBounds = _bounds;
			const auto oldLabel = _labelRect;
			_bounds = bounds;
			_color = color;
			const auto metrics = QFontMetrics(st::semiboldFont->f);
			_name = metrics.elidedText(name, Qt::ElideRight, qMax(0, width() - 18));
			const auto w = metrics.horizontalAdvance(_name) + 12;
			const auto h = metrics.height() + 6;
			_labelRect = QRect(
				qBound(0, _bounds.left() + 6, qMax(0, width() - w)),
				qBound(0, _bounds.top() - h - 2, qMax(0, height() - h)),
				w,
				h);
			_targetName = std::move(name);
			update(oldBounds.united(oldLabel).united(_bounds).united(_labelRect)
				.adjusted(-2, -2, 2, 2));
		}
		if (isHidden()) {
			show();
		}
		raise();
	}

protected:
	void paintEvent(QPaintEvent *) override {
		auto p = QPainter(this);
		p.setRenderHint(QPainter::Antialiasing);
		const auto frame = QRectF(_bounds).adjusted(2, 2, -2, -2);
		p.setPen(QPen(QColor(16, 20, 29, 220), 4));
		p.drawRoundedRect(frame, 5, 5);
		p.setPen(QPen(_color, 2));
		p.drawRoundedRect(frame, 5, 5);

		p.setFont(st::semiboldFont->f);
		p.setPen(QPen(_color, 1));
		p.setBrush(QColor(16, 20, 29));
		p.drawRoundedRect(_labelRect, 4, 4);
		p.setPen(Qt::white);
		p.drawText(_labelRect, Qt::AlignCenter, _name);
	}

private:
	QRect _bounds;
	QRect _labelRect;
	QString _name;
	QString _targetName;
	QColor _color;
};

struct VirtualChild {
	QRect rect;
	int index = 0;
	int count = 0;
};

std::optional<VirtualChild> VirtualChildAt(QWidget *widget, QPoint global) {
	const auto rp = qobject_cast<Ui::RpWidget*>(widget);
	if (!rp) {
		return std::nullopt;
	}

	const auto count = rp->accessibilityChildCount();
	const auto point = rp->mapFromGlobal(global);
	if (count <= 32) {
		for (auto i = 0; i < count; ++i) {
			const auto rect = rp->accessibilityChildRect(i);
			if (rect.contains(point)) {
				return VirtualChild{ rect, i, count };
			}
		}
		return std::nullopt;
	}

	// History exposes an ordered list of rows. A full scan can be expensive
	// because resolving each row may walk the message history.
	if (rp->accessibilityRole() != QAccessible::List) {
		return std::nullopt;
	}
	auto first = 0;
	auto end = count;
	while (first < end) {
		const auto index = first + (end - first) / 2;
		const auto rect = rp->accessibilityChildRect(index);
		if (rect.isEmpty()) {
			break;
		} else if (point.y() < rect.top()) {
			end = index;
		} else if (point.y() > rect.bottom()) {
			first = index + 1;
		} else {
			return rect.contains(point)
				? std::optional(VirtualChild{ rect, index, count })
				: std::nullopt;
		}
	}
	return std::nullopt;
}

struct AccessibleTarget {
	QRect rect;
	QString name;
};

QAccessibleInterface *VisibleAccessibleChildAt(
		QAccessibleInterface *parent,
		QPoint cursor,
		QRect bounds,
		int count) {
	if (const auto hit = parent->childAt(cursor.x(), cursor.y())) {
		if (hit != parent && bounds.intersected(hit->rect()).contains(cursor)) {
			return hit;
		}
	}
	if (count > 64 || dynamic_cast<Ui::Accessible::Item*>(parent)) {
		return nullptr;
	}
	auto best = static_cast<QAccessibleInterface*>(nullptr);
	auto bestArea = int64(0);
	for (auto i = 0; i != count; ++i) {
		const auto child = parent->child(i);
		if (!child || child == parent) {
			continue;
		}
		const auto rect = bounds.intersected(child->rect());
		if (!rect.contains(cursor) || (count > 1 && rect == bounds)) {
			// Several semantic fields can share the entire row rectangle.
			// Their geometry cannot tell which field is under the cursor.
			continue;
		}
		const auto area = int64(rect.width()) * rect.height();
		if (!best || area < bestArea) {
			best = child;
			bestArea = area;
		}
	}
	return best;
}

std::optional<AccessibleTarget> AccessibleTargetAt(QWidget *widget, QPoint cursor) {
	const auto child = VirtualChildAt(widget, cursor);
	if (!child) {
		return std::nullopt;
	}

	auto bounds = QRect(widget->mapToGlobal(child->rect.topLeft()), child->rect.size());
	auto name = QStringLiteral("Child %1/%2").arg(child->index + 1).arg(child->count);
	const auto rp = qobject_cast<Ui::RpWidget*>(widget);
	auto iface = rp->accessibilityChildInterface(child->index);
	std::array<QAccessibleInterface*, 10> visited = {};
	visited.front() = iface;
	for (auto depth = 1; iface && depth != int(visited.size()); ++depth) {
		const auto count = iface->childCount();
		if (count <= 0) {
			break;
		}
		const auto next = VisibleAccessibleChildAt(iface, cursor, bounds, count);
		const auto end = visited.begin() + depth;
		if (!next || std::find(visited.begin(), end, next) != end) {
			break;
		}
		const auto index = iface->indexOfChild(next);
		name += (index >= 0)
			? QStringLiteral(" > %1/%2").arg(index + 1).arg(count)
			: QStringLiteral(" > Child");
		bounds &= next->rect();
		iface = next;
		visited[depth] = iface;
	}
	return AccessibleTarget{
		QRect(widget->mapFromGlobal(bounds.topLeft()), bounds.size()),
		std::move(name),
	};
}

class WidgetInspector final : public QObject {
public:
	WidgetInspector() : QObject(qApp) {
		_timer.setInterval(50);
		connect(&_timer, &QTimer::timeout, this, [this] { updateOutline(); });
	}

	void configure(bool enabled, QColor color) {
		_color = color;
		if (enabled) {
			_timer.start();
			updateOutline();
		} else {
			_timer.stop();
			delete _layer.data();
		}
	}

private:
	void updateOutline() {
		const auto cursor = QCursor::pos();
		const auto target = QApplication::widgetAt(cursor);
		if (!target || !target->isVisible()) {
			if (_layer) {
				_layer->hide();
			}
			return;
		}
		const auto window = target->window();
		const auto child = AccessibleTargetAt(target, cursor);
		const auto local = child ? child->rect : target->rect();
		auto bounds = QRect(
			target->mapTo(window, local.topLeft()),
			local.size()) & QRect(target->mapTo(window, QPoint()), target->size());
		for (auto parent = target->parentWidget();
				parent && parent->window() == window;
				parent = parent->parentWidget()) {
			bounds &= QRect(parent->mapTo(window, QPoint()), parent->size());
			if (parent == window) {
				break;
			}
		}
		if (bounds.width() < 5 || bounds.height() < 5) {
			if (_layer) {
				_layer->hide();
			}
			return;
		}
		if (!_layer || _layer->parentWidget() != window) {
			delete _layer.data();
			_layer = new OutlineLayer(window);
		}
		_layer->setGeometry(window->rect());
		const auto name = child
			? child->name
			: QString::fromLatin1(target->metaObject()->className());
		_layer->highlight(
			bounds,
			QStringLiteral("%1  %2 x %3")
				.arg(name)
				.arg(local.width())
				.arg(local.height()),
			_color);
	}

	QTimer _timer;
	QPointer<OutlineLayer> _layer;
	QColor _color;
};

} // namespace

void RegisterPythonUi(py::module_ &module) {
	using Section = Borrowed<SectionBuilder>;
	using AyuSection = Borrowed<AyuSectionBuilder>;
	using Plugins = Borrowed<Settings::PLEPlugins>;
	py::class_<Section, std::shared_ptr<Section>>(module, "SectionBuilder")
		.def("add_heading", [](const Section &section, const std::string &title) {
			section.get().addSubsectionTitle(rpl::single(QString::fromStdString(title)));
		})
		.def("add_note", [](const Section &section, const std::string &text) {
			section.get().addDividerText(rpl::single(QString::fromStdString(text)));
		})
		.def("add_metric", [](const Section &section, const std::string &title,
				const std::string &value, const std::string &subtitle) {
			return AddMetric(section.get(), title, value, subtitle);
		})
		.def("add_button", [](const Section &section, const std::string &title,
				std::function<void()> callback) {
			section.get().addButton({
				.title = rpl::single(QString::fromStdString(title)),
				.st = &st::settingsButtonNoIcon,
				.onClick = GuardCallback(std::move(callback)),
			});
		});
	py::class_<AyuSection, std::shared_ptr<AyuSection>>(module, "AyuSectionBuilder")
		.def("add_toggle", [](const AyuSection &section, const std::string &title,
				std::function<bool()> getter, std::function<void(bool)> setter) {
			section.get().addToggle({
				.title = rpl::single(QString::fromStdString(title)),
				.getter = GuardCallback(std::move(getter)),
				.setter = GuardCallback(std::move(setter)),
			});
		})
		.def("add_choice", [](const AyuSection &section, const std::string &title,
				const std::vector<std::string> &options, int initial,
				std::function<void(int)> setter) {
			if (initial < 0 || size_t(initial) >= options.size()) {
				throw py::value_error("Initial selection must refer to an option");
			}
			auto labels = std::vector<QString>();
			labels.reserve(options.size());
			for (const auto &option : options) {
				labels.push_back(QString::fromStdString(option));
			}
			const auto text = QString::fromStdString(title);
			section.get().addChooseButton({
				.title = rpl::single(text),
				.boxTitle = rpl::single(text),
				.initialSelection = initial,
				.options = std::move(labels),
				.setter = GuardCallback(std::move(setter)),
			});
		});
	py::class_<Plugins, std::shared_ptr<Plugins>>(module, "PLEPlugins")
		.def_property_readonly("object_name", [](const Plugins &section) {
			return section.get().objectName().toStdString();
		})
		.def_property_readonly("visible", [](const Plugins &section) {
			return section.get().isVisible();
		});
	module.def("set_widget_outlines", [](bool enabled, const std::string &color) {
		const auto parsed = QColor(QString::fromStdString(color));
		if (!parsed.isValid()) {
			throw py::value_error("Expected a Qt color name or #RRGGBB");
		}
		OnGuiThread([enabled, parsed] {
			static const auto inspector = new WidgetInspector();
			inspector->configure(enabled, parsed);
		});
	});
}

std::function<void(SectionBuilder&, AyuSectionBuilder&, Settings::PLEPlugins*)>
MakePythonDrawGui(const py::object &handler) {
	using Callback = std::function<void(py::object, py::object, py::object)>;
	auto callback = handler.cast<Callback>();
	if (!callback) {
		return {};
	}
	return [call = GuardCallback(std::move(callback))](
			SectionBuilder &section,
			AyuSectionBuilder &ayu,
			Settings::PLEPlugins *plugins) {
		const auto gil = py::gil_scoped_acquire();
		const auto builder = std::make_shared<Borrowed<SectionBuilder>>(&section);
		const auto ayuBuilder = std::make_shared<Borrowed<AyuSectionBuilder>>(&ayu);
		const auto pluginSection = std::make_shared<Borrowed<Settings::PLEPlugins>>(plugins);
		const auto cleanup = qScopeGuard([&] {
			builder->value = nullptr;
			ayuBuilder->value = nullptr;
			pluginSection->value = nullptr;
		});
		call(py::cast(builder), py::cast(ayuBuilder), py::cast(pluginSection));
	};
}

} // namespace PLE
