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
#include "plengine/PythonHooks.h"

#include "core/application.h"
#include "data/data_user.h"
#include "history/history_item.h"
#include "main/main_account.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "mtproto/details/mtproto_serialized_request.h"
#include "mtproto/mtp_instance.h"
#include "mtproto/mtproto_response.h"
#include "mtproto/session.h"
#include "plengine/logger/logger.h"
#include "scheme.h"

#include <QtCore/QPointer>
#include <QtCore/QThread>
#include <QtWidgets/QApplication>
#include <pybind11/functional.h>
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include <atomic>
#include <cstring>
#include <limits>
#include <memory>
#include <type_traits>

namespace PLE {
namespace {

namespace py = pybind11;
using Request = MTP::details::SerializedRequest;
using AudioDevice = Webrtc::details::AudioDeviceOpenAL;
using VideoSink = Webrtc::VideoTrack::Sink;
using VideoFrame = VideoSink::FrameForDecode;
using PythonFunction = std::function<py::object(py::tuple)>;

struct BorrowState {
	explicit BorrowState(QThread *thread) : thread(thread) {
	}

	QThread *const thread;
	std::atomic<bool> active = true;
};

class NativeReference {
public:
	virtual ~NativeReference() = default;
	[[nodiscard]] virtual bool valid() const = 0;
	[[nodiscard]] virtual bool exists() const = 0;
};

template <typename T>
struct NativeRef final : NativeReference {
	NativeRef(T *pointer, std::shared_ptr<BorrowState> scope,
			std::function<bool()> present = {})
	: pointer(pointer)
	, scope(std::move(scope))
	, present(std::move(present)) {
	}
	T *pointer;
	std::shared_ptr<BorrowState> scope;
	std::function<bool()> present;

	[[nodiscard]] bool exists() const override {
		return pointer && scope->active.load();
	}

	[[nodiscard]] bool valid() const override {
		return scope->active.load()
			&& QThread::currentThread() == scope->thread
			&& pointer
			&& (!present || present());
	}

	T &get() const {
		if (!valid()) {
			PyErr_SetString(PyExc_ReferenceError,
				"Native reference has expired or belongs to another thread");
			throw py::error_already_set();
		}
		return *pointer;
	}

	template <typename U>
	[[nodiscard]] py::object related(U *value, std::function<bool()> stillPresent = {}) const {
		if (!value) {
			return py::none();
		}
		auto check = [parent = present, child = std::move(stillPresent)] {
			return (!parent || parent()) && (!child || child());
		};
		return py::cast(NativeRef<U>{ value, scope, std::move(check) });
	}
};

class CallScope {
public:
	explicit CallScope(QThread *thread = QThread::currentThread())
	: _state(std::make_shared<BorrowState>(thread)) {
	}
	CallScope(const CallScope &) = delete;
	~CallScope() {
		_state->active.store(false);
	}

	template <typename T>
	py::object ref(T *pointer) const {
		return pointer
			? py::cast(NativeRef<T>{ pointer, _state, {} })
			: py::none();
	}

	template <typename T>
	py::object ref(const QPointer<T> &pointer) const {
		return pointer
			? py::cast(NativeRef<T>{
				pointer.data(),
				_state,
				[pointer] { return !pointer.isNull(); },
			})
			: py::none();
	}

private:
	std::shared_ptr<BorrowState> _state;
};

template <typename T>
auto BindRef(py::module_ &module, const char *name) {
	using Ref = NativeRef<T>;
	return py::class_<Ref, NativeReference>(module, name);
}

template <typename Result, typename T, typename ...Args>
auto Forward(Result(T::*method)(Args...) const) {
	return [method](const NativeRef<T> &self, Args ...args) -> Result {
		return std::invoke(method, self.get(), std::forward<Args>(args)...);
	};
}

template <typename Result, typename T, typename ...Args>
auto Forward(Result(T::*method)(Args...)) {
	return [method](const NativeRef<T> &self, Args ...args) -> Result {
		return std::invoke(method, self.get(), std::forward<Args>(args)...);
	};
}

PythonFunction ReadFunction(
		const py::object &module,
		const char *name,
		bool optional = false) {
	if (optional && !py::hasattr(module, name)) {
		return {};
	}
	const py::object callback = module.attr(name);
	if (callback.is_none()) {
		return {};
	}
	if (!PyCallable_Check(callback.ptr())) {
		throw py::type_error(std::string(name) + " must be callable");
	}
	return py::cpp_function([callback](py::tuple args) {
		return callback(*args);
	}).cast<PythonFunction>();
}

template <typename Result, typename ...Args, typename Dispatch>
std::function<Result(Args...)> MakeHook(
		PythonFunction callback,
		const char *name,
		std::type_identity<Result(Args...)>,
		Dispatch dispatch) {
	if (!callback) {
		return {};
	}
	return [call = std::move(callback), name, dispatch](Args ...args) -> Result {
		const auto gil = py::gil_scoped_acquire();
		try {
			const auto scope = CallScope();
			return dispatch(call, scope, std::forward<Args>(args)...);
		} catch (const std::exception &error) {
			LOG_ERROR("Python hook %s failed: %s\n", name, error.what());
			if constexpr (!std::is_void_v<Result>) {
				return Result();
			}
		}
	};
}

template <typename Signature, typename Dispatch>
auto Hook(const py::object &module, const char *name, Dispatch dispatch) {
	return MakeHook(ReadFunction(module, name), name,
		std::type_identity<Signature>{}, dispatch);
}

template <typename T>
py::object Convert(const CallScope &scope, T &&value) {
	if constexpr (std::is_pointer_v<std::remove_cvref_t<T>>) {
		return scope.ref(value);
	} else {
		return py::cast(value, py::return_value_policy::copy);
	}
}

template <typename Result, typename ...Args>
auto ReferenceHook(
		const py::object &module,
		const char *name,
		std::type_identity<Result(Args...)> signature,
		bool optional) {
	return MakeHook(ReadFunction(module, name, optional), name, signature,
		[](const PythonFunction &call, const CallScope &scope, Args ...args) -> Result {
			auto result = call(py::make_tuple(Convert(scope, args)...));
			if constexpr (!std::is_void_v<Result>) {
				return result.template cast<Result>();
			}
		});
}

template <typename Signature>
auto ReferenceHook(const py::object &module, const char *name, bool optional = false) {
	return ReferenceHook(module, name, std::type_identity<Signature>{}, optional);
}

Request SnapshotRequest(const Request &request) {
	if (!request) {
		return {};
	}
	auto result = Request::Prepare(1);
	*result = *request;
	return result;
}

size_t RequestBodySize(const Request &request) {
	const auto data = request ? &*request : nullptr;
	constexpr auto start = Request::kMessageBodyPosition;
	if (!data || data->size() < start) {
		return 0;
	}
	const auto size = uint32(data->constData()[Request::kMessageLengthPosition]);
	if (size % sizeof(mtpPrime) || size / sizeof(mtpPrime) > size_t(data->size() - start)) {
		return 0;
	}
	return size;
}

py::bytes RequestBodyBytes(const Request &request, size_t limit) {
	const auto size = std::min(RequestBodySize(request), limit);
	return size
		? py::bytes(reinterpret_cast<const char*>(request->constData()
			+ Request::kMessageBodyPosition), size)
		: py::bytes();
}

void ReplaceRequestBody(Request &request, const py::bytes &payload) {
	const auto data = payload.cast<std::string>();
	constexpr auto start = Request::kMessageBodyPosition;
	const auto oldSize = RequestBodySize(request);
	if (!oldSize || data.empty() || data.size() % sizeof(mtpPrime)
		|| data.size() > size_t(std::numeric_limits<mtpPrime>::max())) {
		throw py::value_error("Expected a non-empty, word-aligned request body");
	}
	const auto oldWords = qsizetype(oldSize / sizeof(mtpPrime));
	const auto newWords = qsizetype(data.size() / sizeof(mtpPrime));
	const auto tail = request->size() - start - oldWords;
	auto replacement = SnapshotRequest(request);
	replacement->resize(start + newWords + tail);
	const auto target = replacement->data();
	target[Request::kMessageLengthPosition] = mtpPrime(data.size());
	std::memcpy(target + start, data.data(), data.size());
	if (tail) {
		std::memcpy(target + start + newWords,
			request->constData() + start + oldWords,
			tail * sizeof(mtpPrime));
	}
	request = std::move(replacement);
}

py::object TransportSession(const CallScope &scope, uintptr_t guard) {
	return guard
		? scope.ref(*reinterpret_cast<const QPointer<MTP::details::Session>*>(guard))
		: py::none();
}

py::object TransportInstance(const CallScope &scope, uintptr_t instance) {
	return instance
		? scope.ref(*reinterpret_cast<const QPointer<MTP::Instance>*>(instance))
		: py::none();
}

struct PythonContext {
	py::object application;
	py::object activeSession;
	py::object activeUser;
	ExAddToQueue queue;
};

PythonContext MakeContext(
		const CallScope &scope,
		Core::Application &application,
		Main::Session *session,
		ExAddToQueue queue) {
	return {
		scope.ref(&application),
		scope.ref(session),
		scope.ref(session ? session->user().get() : nullptr),
		queue,
	};
}

template <typename Callback>
void Queue(ExAddToQueue queue, Callback callback) {
	if (!queue || !callback) {
		throw py::value_error("Expected a callable and an initialized queue");
	}
	const auto release = py::gil_scoped_release();
	queue([callback = std::move(callback)] {
		const auto gil = py::gil_scoped_acquire();
		try {
			callback();
		} catch (const std::exception &error) {
			LOG_ERROR("Python queued callback failed: %s\n", error.what());
		}
	});
}

py::bytes CopyPlane(Webrtc::FrameChannel plane, QSize size) {
	if (!plane.data || size.isEmpty() || plane.stride < size.width()) {
		throw py::value_error("The video plane is unavailable");
	}
	auto data = std::string(size_t(size.width()) * size.height(), '\0');
	const auto source = static_cast<const char*>(plane.data);
	for (auto row = 0; row < size.height(); ++row) {
		std::memcpy(data.data() + size_t(row) * size.width(),
			source + size_t(row) * plane.stride, size.width());
	}
	return py::bytes(data);
}

std::tuple<int, int, int, int> Geometry(const QWidget &widget) {
	const auto rect = widget.geometry();
	return { rect.x(), rect.y(), rect.width(), rect.height() };
}

} // namespace

void RegisterPythonHooks(py::module_ &module) {
	py::class_<MsgId>(module, "MsgId")
		.def(py::init<int64>(), py::arg("value"))
		.def_readonly("bare", &MsgId::bare);
	py::class_<MessageFlags>(module, "MessageFlags")
		.def(py::init([](uint64 value) {
			return MessageFlags::from_raw(value);
		}), py::arg("value") = 0)
		.def_property_readonly("value", &MessageFlags::value);
	py::class_<MTP::Response>(module, "Response")
		.def_readonly("requestId", &MTP::Response::requestId)
		.def_readonly("outerMsgId", &MTP::Response::outerMsgId)
		.def_property("reply", [](const MTP::Response &response) {
			return py::bytes(reinterpret_cast<const char*>(response.reply.constData()),
				response.reply.size() * sizeof(mtpPrime));
		}, [](MTP::Response &response, const py::bytes &payload) {
			const auto data = payload.cast<std::string>();
			if (data.size() % sizeof(mtpPrime)) {
				throw py::value_error("reply must contain whole TL words");
			}
			auto replacement = mtpBuffer(qsizetype(data.size() / sizeof(mtpPrime)));
			if (!data.empty()) {
				std::memcpy(replacement.data(), data.data(), data.size());
			}
			response.reply.swap(replacement);
		})
		.def("copy", [](const MTP::Response &response) { return response; });
	py::class_<NativeReference>(module, "NativeReference")
		.def_property_readonly("valid", &NativeReference::valid)
		.def("__bool__", &NativeReference::exists);
	py::class_<Request>(module, "SerializedRequest")
		.def_property_readonly("requestId", [](const Request &request) {
			return request ? request->requestId : 0;
		})
		.def_property_readonly("msgId", [](const Request &request) {
			return (request && request->size() > Request::kMessageBodyPosition)
				? request.getMsgId()
				: mtpMsgId(0);
		})
		.def_property_readonly("seqNo", [](const Request &request) {
			return (request && request->size() > Request::kMessageBodyPosition)
				? request.getSeqNo()
				: uint32(0);
		})
		.def_property("body", [](const Request &request) {
			return RequestBodyBytes(request, std::numeric_limits<size_t>::max());
		}, &ReplaceRequestBody)
		.def("body_prefix", &RequestBodyBytes, py::arg("limit"))
		.def("copy", &SnapshotRequest);
	BindRef<std::string>(module, "TextOutput")
		.def_property("value", [](const NativeRef<std::string> &self) {
			return self.get();
		}, [](const NativeRef<std::string> &self, std::string value) {
			self.get() = std::move(value);
		});
	py::enum_<FilteredState>(module, "FilteredState")
		.value("NoMatch", NoMatch)
		.value("Filtered", Filtered)
		.value("RejectFurtherFiltering", RejectFurtherFiltering);
	py::enum_<Ui::EventState>(module, "EventState")
		.value("Default", Ui::Default)
		.value("False_", Ui::False)
		.value("True_", Ui::True)
		.value("StopAndReturnTrue", Ui::StopAndReturnTrue)
		.value("StopAndReturnFalse", Ui::StopAndReturnFalse)
		.value("StopAndReturnDefault", Ui::StopAndReturnDefault);

	BindRef<Core::Application>(module, "Application")
		.def_property_readonly("name", [](const NativeRef<Core::Application> &self) {
			(void)self.get();
			return QCoreApplication::applicationName().toStdString();
		});
	BindRef<Main::Session>(module, "Session")
		.def_property_readonly("user_id", [](const NativeRef<Main::Session> &self) {
			return self.get().userId().bare;
		})
		.def_property_readonly("user", [](const NativeRef<Main::Session> &self) {
			return self.related(self.get().user().get());
		});
	BindRef<UserData>(module, "UserData")
		.def_property_readonly("name", [](const NativeRef<UserData> &self) {
			return self.get().name().toStdString();
		})
		.def_property_readonly("username", [](const NativeRef<UserData> &self) {
			return self.get().username().toStdString();
		});
	BindRef<History>(module, "History")
		.def_property_readonly("peer_name", [](const NativeRef<History> &self) {
			return self.get().peer->name().toStdString();
		});
	BindRef<HistoryItem>(module, "HistoryItem")
		.def_property_readonly("id", [](const NativeRef<HistoryItem> &self) {
			return self.get().id;
		})
		.def_property_readonly("text", [](const NativeRef<HistoryItem> &self) {
			return self.get().originalText().text.toStdString();
		})
		.def_property_readonly("history", [](const NativeRef<HistoryItem> &self) {
			return self.related(self.get().history().get());
		})
		.def_property_readonly("service", Forward(&HistoryItem::isService))
		.def("set_text", [](const NativeRef<HistoryItem> &self, const std::string &text) {
			self.get().setText({ .text = QString::fromStdString(text) });
		});
	BindRef<const MTPDmessage>(module, "MessageData")
		.def_property_readonly("id", [](const NativeRef<const MTPDmessage> &self) {
			return self.get().vid().v;
		})
		.def_property_readonly("text", [](const NativeRef<const MTPDmessage> &self) {
			return qs(self.get().vmessage()).toStdString();
		});
	BindRef<QWidget>(module, "Widget")
		.def_property_readonly("object_name", [](const NativeRef<QWidget> &self) {
			return self.get().objectName().toStdString();
		})
		.def_property_readonly("geometry", [](const NativeRef<QWidget> &self) {
			return Geometry(self.get());
		})
		.def_property_readonly("visible", Forward(&QWidget::isVisible));
	BindRef<Ui::RpWidget>(module, "RpWidget")
		.def_property_readonly("object_name", [](const NativeRef<Ui::RpWidget> &self) {
			return self.get().objectName().toStdString();
		})
		.def_property_readonly("class_name", [](const NativeRef<Ui::RpWidget> &self) {
			return std::string(self.get().metaObject()->className());
		})
		.def_property_readonly("geometry", [](const NativeRef<Ui::RpWidget> &self) {
			return Geometry(self.get());
		})
		.def_property_readonly("child_count", [](const NativeRef<Ui::RpWidget> &self) {
			return self.get().findChildren<QWidget*>(Qt::FindDirectChildrenOnly).size();
		})
		.def_property_readonly("children", [](const NativeRef<Ui::RpWidget> &self) {
			auto children = py::list();
			for (const auto widget : self.get().findChildren<QWidget*>(Qt::FindDirectChildrenOnly)) {
				const auto guard = QPointer<QWidget>(widget);
				children.append(self.related(widget, [guard] { return !guard.isNull(); }));
			}
			return children;
		})
		.def("update", [](const NativeRef<Ui::RpWidget> &self) {
			self.get().update();
		});
	BindRef<QEvent>(module, "Event")
		.def_property_readonly("type", [](const NativeRef<QEvent> &self) {
			return int(self.get().type());
		})
		.def_property("accepted", [](const NativeRef<QEvent> &self) {
			return self.get().isAccepted();
		}, [](const NativeRef<QEvent> &self, bool accepted) {
			self.get().setAccepted(accepted);
		});
	BindRef<Ui::PseudoPopup>(module, "Popup")
		.def("add_action", [](const NativeRef<Ui::PseudoPopup> &self,
				const std::string &text, std::function<void()> callback) {
			if (!callback) {
				throw py::value_error("Expected a callable");
			}
			self.get().addAction(text, [callback = std::move(callback)] {
				const auto gil = py::gil_scoped_acquire();
				try {
					callback();
				} catch (const std::exception &error) {
					LOG_ERROR("Python popup action failed: %s\n", error.what());
				}
			});
		})
		.def("add_separator", [](const NativeRef<Ui::PseudoPopup> &self) {
			self.get().addSeparator();
		});
	BindRef<MTP::details::Session>(module, "TransportSession")
		.def_property_readonly("name", [](const NativeRef<MTP::details::Session> &self) {
			return self.get().objectName().toStdString();
		});
	BindRef<MTP::Instance>(module, "TransportInstance")
		.def_property_readonly("test_mode", Forward(&MTP::Instance::isTestMode))
		.def_property_readonly("main_dc", Forward(&MTP::Instance::mainDcId));

	BindRef<AudioDevice::Data>(module, "AudioFrame");
	BindRef<AudioDevice>(module, "AudioDevice")
		.def_property_readonly("sample_rate", Forward(&AudioDevice::pluginRecordingSampleRate))
		.def_property_readonly("channels", Forward(&AudioDevice::pluginRecordingChannels))
		.def("read_pcm", [](const NativeRef<AudioDevice> &self,
				const NativeRef<AudioDevice::Data> &frame) {
			const auto data = self.get().pluginRecordedPcm(frame.get());
			return py::bytes(data.constData(), data.size());
		})
		.def("write_pcm", [](const NativeRef<AudioDevice> &self,
				const NativeRef<AudioDevice::Data> &frame, const py::bytes &pcm) {
			const auto data = pcm.cast<std::string>();
			if (!self.get().pluginReplaceRecordedPcm(
					frame.get(), QByteArray::fromStdString(data))) {
				throw py::value_error("Expected PCM from this device with the original byte count");
			}
		});
	BindRef<VideoSink>(module, "VideoSink")
		.def_property_readonly("has_frame", Forward(&VideoSink::firstPresentHappened));
	BindRef<VideoFrame>(module, "VideoFrame")
		.def_property_readonly("format", [](const NativeRef<VideoFrame> &self) {
			return int(self.get().frame->format);
		})
		.def_property_readonly("rotation", [](const NativeRef<VideoFrame> &self) {
			return self.get().frame->rotation;
		})
		.def_property_readonly("size", [](const NativeRef<VideoFrame> &self) {
			const auto frame = self.get().frame;
			const auto size = frame->original.isNull()
				? frame->yuv420.size
				: frame->original.size();
			return std::make_pair(size.width(), size.height());
		})
		.def_property_readonly("stride", [](const NativeRef<VideoFrame> &self) {
			return self.get().frame->original.bytesPerLine();
		})
		.def("yuv_planes", [](const NativeRef<VideoFrame> &self) -> py::object {
			const auto frame = self.get().frame;
			if (frame->format != Webrtc::FrameFormat::YUV420) {
				return py::none();
			}
			const auto &yuv = frame->yuv420;
			return py::make_tuple(CopyPlane(yuv.y, yuv.size),
				CopyPlane(yuv.u, yuv.chromaSize), CopyPlane(yuv.v, yuv.chromaSize));
		})
		.def_property("argb", [](const NativeRef<VideoFrame> &self) -> py::object {
			const auto &image = self.get().frame->original;
			if (image.isNull()) {
				return py::none();
			}
			return py::bytes(
				reinterpret_cast<const char*>(image.constBits()), image.sizeInBytes());
		}, [](const NativeRef<VideoFrame> &self, const py::bytes &bytes) {
			const auto frame = self.get().frame;
			const auto data = bytes.cast<std::string>();
			if (frame->original.isNull()
				|| data.size() != size_t(frame->original.sizeInBytes())) {
				throw py::value_error("Expected an ARGB frame with the original byte count");
			}
			std::memcpy(frame->original.bits(), data.data(), data.size());
			frame->prepared = QImage();
		});

	py::class_<PythonContext>(module, "MemData")
		.def_readonly("application", &PythonContext::application)
		.def_readonly("active_session", &PythonContext::activeSession)
		.def_readonly("active_user", &PythonContext::activeUser)
		.def_readonly("applicationAddr", &PythonContext::application)
		.def_readonly("activeSessionPtr", &PythonContext::activeSession)
		.def_readonly("activeUserPtr", &PythonContext::activeUser)
		.def("addToQueue", [](const PythonContext &context, std::function<void()> callback) {
			Queue(context.queue, std::move(callback));
		})
		.def("with_context", [](const PythonContext &context,
				std::function<void(py::object)> callback) {
			if (!callback) {
				throw py::value_error("Expected a callable");
			}
			const auto queue = context.queue;
			Queue(queue, std::function<void()>([queue, callback = std::move(callback)] {
				auto &app = Core::App();
				const auto session = app.domain().accounts().empty()
					? nullptr
					: app.activeAccount().maybeSession();
				const auto scope = CallScope();
				callback(py::cast(MakeContext(scope, app, session, queue)));
			}));
		});
}

void SetupPythonContext(
		const py::object &module,
		Core::Application &application,
		Main::Session *session,
		ExAddToQueue queue) {
	const auto callback = ReadFunction(module, "memData");
	if (!callback) {
		throw py::type_error("memData must be callable");
	}
	const auto scope = CallScope(application.thread());
	callback(py::make_tuple(MakeContext(scope, application, session, queue)));
}

PythonHooks LoadPythonHooks(const py::object &module) {
	return {
		.filter = ReferenceHook<PLEFunDoFilterHistoryItem>(module, "doFilterHistoryItem"),
		.excludeDeletion = ReferenceHook<PLEFunExcludeDeletion>(module, "doExcludeDeleted"),
		.historyItem = Hook<PLEFunHIConstructor>(module, "handleHIConstruct",
			[](const PythonFunction &call, const CallScope &scope,
					HistoryItem *item, History *history, MsgId id,
					const MTPDmessage &message, MessageFlags flags) {
				return call(py::make_tuple(
					scope.ref(item), scope.ref(history), id, scope.ref(&message), flags
				)).cast<bool>();
			}),
		.prepareMessage = Hook<PLEFunDoPreProcessMessage>(module, "doPreProcessMessage",
			[](const PythonFunction &call, const CallScope &,
					std::string *input, std::string *output) {
				*output = *input;
				auto value = *input;
				const auto valueScope = CallScope();
				const auto result = call(py::make_tuple(*input, valueScope.ref(&value)));
				*output = result.is_none() ? std::move(value) : result.cast<std::string>();
			}),
		.drawPopup = ReferenceHook<PLEFunDrawPopupItem>(module, "doDrawPopup"),
		.widgetEvent = Hook<Ui::PluginEventHandlerNotptr>(module, "handleRpEvent",
			[](const PythonFunction &call, const CallScope &scope,
					Ui::RpWidget *widget, QEvent *event) {
				if (!widget || !event || event->type() == QEvent::DeferredDelete
					|| event->type() == QEvent::Destroy) {
					return Ui::Default;
				}
				return call(py::make_tuple(
					scope.ref(QPointer<Ui::RpWidget>(widget)), scope.ref(event)
				)).cast<Ui::EventState>();
			}),
		.request = Hook<PLEFunMTPRequestHandler>(module, "handleMTPRequest",
			[](const PythonFunction &call, const CallScope &, Request request) {
				call(py::make_tuple(SnapshotRequest(request)));
			}),
		.proxyRequest = Hook<PLEFunMTPRequestMiddleman>(module, "proxyMTPRequest",
			[](const PythonFunction &call, const CallScope &, Request *request) {
				auto snapshot = py::cast(SnapshotRequest(*request));
				const auto stop = call(py::make_tuple(snapshot)).cast<bool>();
				*request = SnapshotRequest(snapshot.cast<const Request&>());
				return stop;
			}),
		.response = Hook<PLEFunMTPResponseHandler>(module, "handleMTPResponse",
			[](const PythonFunction &call, const CallScope &scope,
					MTP::Response response, uintptr_t guard, uintptr_t instance, bool main) {
				call(py::make_tuple(std::move(response),
					TransportSession(scope, guard), TransportInstance(scope, instance), main));
			}),
		.proxyResponse = Hook<PLEFunMTPResponseMiddleman>(module, "proxyMTPResponse",
			[](const PythonFunction &call, const CallScope &scope,
					MTP::Response *response, uintptr_t guard, uintptr_t instance, bool main) {
				auto snapshot = py::cast(*response, py::return_value_policy::copy);
				const auto stop = call(py::make_tuple(snapshot, TransportSession(scope, guard),
					TransportInstance(scope, instance), main)).cast<bool>();
				response->reply = snapshot.cast<const MTP::Response&>().reply;
				return stop;
			}),
		.audio = ReferenceHook<Webrtc::PluginAudioHandlerNP>(module, "proxyAudioFrame", true),
		.video = ReferenceHook<Webrtc::PluginVideoHandlerNP>(module, "proxyVideoFrame", true),
	};
}

} // namespace PLE
