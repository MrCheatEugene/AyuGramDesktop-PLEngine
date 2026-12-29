/*
Emil Kh, AKA Pomorgite - t.me/Pomorgite // pmrgt.com
AyuGram Plugin engine, 2026 // t.me/ayuplugg
Follows GNU GPL v3 and Telegram Desktop licensing.

The code below was written mostly by a human, but was 
altered/contains small edits, made by a generative AI model.
Most of PLEngine code is written by a human being, yet sometimes
some research has to be done, or some parts to be writen by someome else.

If someone can make it better, please submit a Pull Request, It'll be reviewed,
and your contribution will help a lot. 
*/

#include "PLEMains.h"
#include "plengine/PythonHooks.h"
#include "plengine/PythonUi.h"
#include "scheme.h"
#include <core/application.h>
#include "plengine/helpers/PluginProxyStyle.h"
#include "apiwrap.h"
#include <base/unixtime.h>
#include <Shlwapi.h>
#include "shellapi.h"
#include <pybind11/embed.h>
#include <pybind11/functional.h>
#include <filesystem>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <QtWidgets/QStyleFactory>
#include <cstring>
#include "plengine/helpers/MixedServer.h"
#undef small // since Small is used by data_session in TGAPI, and it's conflicting with shellapi
#include "MainQueue.h"
#include <ayu/utils/telegram_helpers.h>
#include "main/main_session.h"
#include <ui/PLEHooks.h>
#include <webrtc/PLEHooks.h>
#include "api/api_updates.h"
#include <stddef.h>
#include <thread>
#include "main/main_domain.h"
#include "crl/crl_on_main.h"
#include "main/main_account.h"
#include "data/data_changes.h"
#include "data/data_session.h"
#include "data/data_msg_id.h"
#include "data/data_types.h"
#include "history/history_item.h"
#include "mtproto/details/mtproto_serialized_request.h"
#include "mtproto/mtproto_response.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"
#include "logger/logger.h"
#include <QtCore/QDir>
#include <QtCore/QMap>
#include <QtCore/QString>
#include <QtCore/QList>
#include <ranges>

using json = nlohmann::json;
using namespace ns;
std::condition_variable cv;
namespace py = pybind11;
PYBIND11_EMBEDDED_MODULE(ayu_tl, m) {
#include "scheme-pybind.inc"
	PLE::RegisterPythonUi(m);

	PLE::RegisterPythonHooks(m);
}

namespace ns {
	void to_json(nlohmann::json& j, const ns::DefaultJSONResponse& p) {
		j = nlohmann::json{ {"ok", p.ok}, {"error", p.error}, {"result_json", p.result_json} };
	}

	void from_json(const nlohmann::json& j, ns::DefaultJSONResponse& p) {
		j.at("ok").get_to(p.ok);
		j.at("error").get_to(p.error);
		j.at("result_json").get_to(p.result_json);
	}

	void to_json(nlohmann::json& j, const ns::SimplifiedTGAccount& p) {
		j = json{ {"index", p.index},
				 {"auth_key", p.auth_key},
				 {"dc", p.dc},
				 {"user_id", p.user_id},
				 {"username", p.username},
				 {"first_name", p.first_name},
				 {"last_name", p.last_name}
		};
	}

	void from_json(const nlohmann::json& j, ns::SimplifiedTGAccount& p) {
		j.at("index").get_to(p.index);
		j.at("auth_key").get_to(p.auth_key);
		j.at("dc").get_to(p.dc);
		j.at("user_id").get_to(p.user_id);
		j.at("username").get_to(p.username);
		j.at("first_name").get_to(p.first_name);
		j.at("last_name").get_to(p.last_name);
	}
}

int pollingRate = 1000; // ms

ApiWrap* activeAccWrapper;
SharedMemHelper memHelper;
std::queue<std::function<void()>>* GetQueuePtr() { return &MainQueue; }

void AddToQueue(const std::function<void()>& func) {
	LOG_DEBUG(std::string("Added function at address " + uintToJSON((uintptr_t)&func) + " to main queue.\n").c_str());
	{
		std::lock_guard<std::mutex> lock(queueMutex);
		MainQueue.push(func);
	}
	cv.notify_one();
}

std::string OKResponse(bool ok = true, std::string errors = "", std::string res = "") {
	ns::DefaultJSONResponse aok = { ok, errors, res };
	json aokj = aok;
	return aokj.dump().c_str();
}

std::string to_hex_string(bytes::const_span data) {
	std::ostringstream oss;
	oss << std::hex << std::setfill('0');
	for (auto b : data) {
		oss << std::setw(2) << static_cast<int>(gsl::to_integer<unsigned char>(b));
	}
	return oss.str();
}

std::string GetTrustedNameByType(TypeTrust t) {
	return std::string(t == TypeTrust::runtime ? "Remote Code Execution" : t == TypeTrust::session
		? "Sessions and accounts"
		: "Updates & Events");
}

std::vector<std::string>* GetTrustedByType(TypeTrust t) {
	return &(t == TypeTrust::runtime ? trusted.runtime : t == TypeTrust::session ? trusted.session : trusted.events);
}

std::string getUA(const httplib::Request& req) {
	return (req.has_header("User-Agent")
		? req.get_header_value("User-Agent")
		: (req.has_header("user-agent") ? req.get_header_value("user-agent") : "No user agent provided"));
}

bool IsTrustedUA(std::string ua, TypeTrust trust) {
	if (getenv("AYUPL_DISABLESECURITYFEATURES") != nullptr&& std::string(getenv("AYUPL_DISABLESECURITYFEATURES")) == "1") {
		printf("Trust checks are skipped, since AYUPL_DISABLESECURITYFEATURES is set.\n Requested trust elevation type: %s\n", GetTrustedNameByType(trust).c_str());
		return true;
	}
	auto trustedScope = GetTrustedByType(trust);
	bool good = std::find(trustedScope->begin(), trustedScope->end(), ua) != trustedScope->end();
	if (!good) {
		wchar_t a[2048];
		mbstowcs(a,
			std::string("Some application or plug-in is trying to elevate their permissions. Type of elevation: " +
				GetTrustedNameByType(trust) +
				".  Please confirm, or "
				"decline this request. U/A:" +
				ua)
			.c_str(),
			2048);

		good = IDOK == MessageBox(NULL, a, L"Security warning", MB_OKCANCEL);
		if (good) {
			trustedScope->push_back(ua);
		}
	}

	return good;
}

void updMemHelp() {
	while (1) {
		memHelper.applicationAddr = (uintptr_t)&Core::App();
		memHelper.isSharingScreen = Core::App().isSharingScreen();
		memHelper.addToQueue = &AddToQueue;
		memHelper.activeUserPtr = Core::App().activeAccount().session().user();
		mbstowcs(memHelper.currentAccountName, memHelper.activeUserPtr->name().toStdString().c_str(), 255);
		Sleep(pollingRate);
	}
}

void updIsOnline() {
	while (true) {
		for (size_t i = 0; i < FunctionsOnIsOnline.size(); i++) {
			if ((bool)FunctionsOnIsOnline.at(i)() == true) {
				if (const auto controller = Core::App().activeWindow()->sessionController()) {
					controller->session()
						.updates()
						.api()
						.request(MTPaccount_UpdateStatus(MTP_bool(false)))
						.send();
				}
				break;
			}
		}
		Sleep(2000);
	}
}

void openPluginsFolder()
{
	std::system(("explorer \""+ getPLFolder()+"\"").c_str());
}

void loadMem() {
	if (memHelper.isEnabled == false) {
		memHelper.isEnabled = true;
		std::thread th(updMemHelp);
		th.detach();
	}
}

std::string uintToJSON(uintptr_t addr) {
	json b;
	char addrv[128];
	sprintf(addrv, "%p", reinterpret_cast<void*>(addr));
	b["address"] = addrv;
	return b.dump();
}

std::string getPLFolder() {
	return QDir(QCoreApplication::applicationDirPath()).filePath(u"plugins"_q).toStdString();
}

void processDLL(std::string dll) {
	std::string dllPath = std::string("[" + dll + "] ");
	const auto path = QString::fromStdString(dll).toStdWString();
	const auto dllInstance = LoadLibraryW(path.c_str());

	if (dllInstance == NULL) {
		wchar_t a[512];
		std::string err = std::string("DLL ") + dll + std::string(" failed to load with code ") + std::to_string(GetLastError());
		mbstowcs(a, err.c_str(),
			512);
		LOG_ERROR((err + std::string("\n")).c_str());
		MessageBox(NULL, a, L"Plugin load error", MB_OK);
		return;
	}

	const auto info = reinterpret_cast<InternalPluginInfo>(GetProcAddress(dllInstance, "pluginInfo"));
	auto pl = info ? info() : nullptr;
	if (pl == NULL) {
		FreeLibrary(dllInstance);
		wchar_t a[512];
		std::string err = std::string("DLL ") + dll + std::string(" 's global structure failed to load with code  ") + std::to_string(GetLastError());
		LOG_ERROR((err + std::string("\n")).c_str());
		mbstowcs(
			a, err.c_str(), 512);

		MessageBox(NULL, a, L"Plugin execution error", MB_OK);
		return;
	}
	
	InternalSetup set_func = (InternalSetup)GetProcAddress(dllInstance, "internalSetup");
	InternalLoop loop_func = (InternalLoop)GetProcAddress(dllInstance, "internalLoop");
	InternalDoFilterHistoryItem func = (InternalDoFilterHistoryItem)GetProcAddress(dllInstance, "doFilterHistoryItem");
	InternalLegacyDoPreProcessMessage func2_l =
		(InternalLegacyDoPreProcessMessage)GetProcAddress(dllInstance, "doPreProcessMessage"); // signature for a typical 64-bit legacy plugin, which uses char*, char* instead of std::string's
	InternalDoPreProcessMessage func2 = (InternalDoPreProcessMessage)GetProcAddress(dllInstance, "doPreProcessMessageStd");
	InternalIsOnline func4 = (InternalIsOnline)GetProcAddress(dllInstance, "doReturnIsOnline");
	InternalExcludeDeletion func5 = (InternalExcludeDeletion)GetProcAddress(dllInstance, "doExcludeDeleted");
	InternalDrawGUI func6 = (InternalDrawGUI)GetProcAddress(dllInstance, "doDrawGUI");
	InternalDrawPopupItem func7 = (InternalDrawPopupItem)GetProcAddress(dllInstance, "doDrawPopup");
	Ui::PluginEventHandler func8 = (Ui::PluginEventHandler)GetProcAddress(dllInstance, "handleRpEvent"); // the Ui:: decl is important cuz we have the same name in AyuPlugin.QT.h, they're the same function
	InternalHIConstructor func9 = (InternalHIConstructor)GetProcAddress(dllInstance, "handleHIConstruct");
	InternalMTPResponseHandler func10 = (InternalMTPResponseHandler)GetProcAddress(dllInstance, "handleMTPResponse");
	InternalMTPResponseMiddleman func11 = (InternalMTPResponseMiddleman)GetProcAddress(dllInstance, "proxyMTPResponse");
	InternalMTPRequestHandler func12 = (InternalMTPRequestHandler)GetProcAddress(dllInstance, "handleMTPRequest");
	InternalMTPRequestMiddleman func13 = (InternalMTPRequestMiddleman)GetProcAddress(dllInstance, "proxyMTPRequest");

	Webrtc::PluginAudioHandler func14 = (Webrtc::PluginAudioHandler)GetProcAddress(dllInstance, "proxyAudioFrame");
	Webrtc::PluginVideoHandler func15 = (Webrtc::PluginVideoHandler)GetProcAddress(dllInstance, "proxyVideoFrame");
	auto pls = (InternalPluginStyles)GetProcAddress(dllInstance, "pluginStyles");
	

	PluginData d;
	char _b[2048];
	wcstombs(_b, pl->name, 2048);
	char __b[2048];
	wcstombs(__b, pl->description, 2048);
	d.name = _b;
	d.description = __b;
	d.modulePath = dll;
	d.hooksList = "";
	if (func8 != NULL) {
		d.hooksList += "Can modify UI (RPWidget) \n";
		LOG_DEBUG(std::string(dllPath + "Got RPWidget Event Hook!\n").c_str());
		Ui::RegisterEventHook(func8);
	}
	if (pls != NULL) {
		d.hooksList += "Can modify QT styles (QT2D) \n";
		LOG_DEBUG(std::string(dllPath + "Got Styles Hook!\n").c_str());
		ClassesOnStyle.push_back(pls());
	}

	if (func != NULL) {
		FunctionsOnFilter.push_back(func);
		d.hooksList += "Shared filters hook (can filter out messages before shared filters) \n";
		LOG_DEBUG(std::string(dllPath + "Got shared filters function handle!\n").c_str());
	}
	if (func2 != NULL) {
		FunctionsOnPrepare.push_back(func2);
		d.hooksList += "Message preparation hook (can intercept your messages, and change them on send time) \n";
		LOG_DEBUG(std::string(dllPath + "Got message preparation function handle!\n").c_str());
	}
	if (func2_l != NULL) {
		FunctionsOnPrepare_Legacy.push_back(func2_l);
		d.hooksList += "Legacy message preparation hook (can intercept your messages, and change them on send time, has issues and may corrupt your messages) \n";
		LOG_DEBUG(std::string(dllPath + "Got message preparation function handle (legacy)!\n").c_str());
	}
	if (func4 != NULL) {
		FunctionsOnIsOnline.push_back(func4);
		d.hooksList += "Online hook (can modify your online state) \n";
		LOG_DEBUG(std::string(dllPath + "Got online function handle!\n").c_str());
	}
	if (func5 != NULL) {
		FunctionsExcludeDeleted.push_back(func5);
		d.hooksList += "Exclude deletion hook (can exclude messages out of \"save deleted\") \n";

		LOG_DEBUG(std::string(dllPath + "Got InternalExcludeDeletion function handle!\n").c_str());
	}
	if (func6 != NULL) {
		FunctionsDrawGUI.push_back(func6);
		d.hooksList += "Can draw GUI \n";

		d.drawGUI = func6;
		LOG_DEBUG(std::string(dllPath + "Got DrawGUI function handle!\n").c_str());
	}
	if (func7 != NULL) {
		FunctionsDrawPopup.push_back(func7);
		d.hooksList += "Can add popup items \n";
		d.drawPopupItem = func7;
		LOG_DEBUG(std::string(dllPath + "Got Popup Item function handle!\n").c_str());
	}
	if (func9 != NULL) {
		FunctionsOnHI.push_back(func9);
		d.hooksList += "Can read and modify messages at render \n";
		LOG_DEBUG(std::string(dllPath + "Got HistoryItem Hook!\n").c_str());
	}
	if (func10 != NULL) {
		FunctionsOnMTP.push_back(func10);
		d.hooksList += "Can read every MTProto response (all user data)\n";
		LOG_DEBUG(std::string(dllPath + "Got MTProto tap hook!\n").c_str());
	}
	if (func11 != NULL) {
		FunctionsOnMTPMM.push_back(func11);
		d.hooksList += "Can modify MTProto responses (and client behaviour)\n";
		LOG_DEBUG(std::string(dllPath + "Got MTProto middleman hook!\n").c_str());
	}
	if (func12 != NULL) {
		FunctionsOnMTPR.push_back(func12);
		d.hooksList += "Can read every MTProto request (all user data)\n";
		LOG_DEBUG(std::string(dllPath + "Got MTProto request tap hook!\n").c_str());
	}
	if (func13 != NULL) {
		FunctionsOnMTPRMM.push_back(func13);
		d.hooksList += "Can modify MTProto requests (and client behaviour)\n";
		LOG_DEBUG(std::string(dllPath + "Got MTProto requests middleman hook!\n").c_str());
	}
	// This code was altered by a generative model
	if (func14 != NULL) {
		Webrtc::RegisterAudioHook(func14);
		d.hooksList += "Can read and modify microphone audio before they're sent\n";
		LOG_DEBUG(std::string(dllPath + "Got audio tap hook!\n").c_str());
	}
	if (func15 != NULL) {
		Webrtc::RegisterVideoHook(func15);
		d.hooksList += "Can modify locally displayed video frames\n";
		d.hooksList += "Can read and modify webcam/screenshare feed before they're sent\n";
		LOG_DEBUG(std::string(dllPath + "Got video tap hook!\n").c_str());
	}
	// End of altered AI code
	d.usesHooks = d.hooksList.length() > 0; // simpler method
	const auto session = Core::App().maybePrimarySession();
	pl->memData.activeUserPtr = session ? uintptr_t(session->user().get()) : 0;
	pl->memData.activeSessionPtr = uintptr_t(session);
	pl->memData.addToQueue = &AddToQueue;
	pl->memData.applicationAddr = (uintptr_t)&Core::App();
	LOG_DEBUG(std::string(dllPath + "Shared memory pointers successfully!\n").c_str());

	if (set_func != NULL) {
		d.hooksList += "Has Setup function (will run once on startup) \n";
	}
	if (loop_func != NULL) {
		d.hooksList += "Has Loop function (will run in a loop) \n";
	}
	pluginsData.push_back(d);

	if(set_func!=NULL){
		LOG_DEBUG(std::string(dllPath + "Exec-ing setup..\n").c_str());
		set_func();
	}
	if (loop_func != NULL) {
		LOG_DEBUG(std::string(dllPath + "Exec-ing loop..\n").c_str());
		std::thread([loop = std::move(loop_func)] {
			try {
				while (true) {
					loop();
				}
			} catch (const std::exception &error) {
				LOG_ERROR("Plugin loop failed: %s\n", error.what());
			}
		}).detach();
	}
}

namespace {

void RunPythonPlugin(
		const std::string &dll,
		const std::string &dllPath,
		const py::dict &modules,
		const py::str &moduleName,
		bool &registered) {
	const auto path = std::filesystem::path(QString::fromStdString(dll).toStdWString());
	const auto util = py::module_::import("importlib.util");
	const auto spec = util.attr("spec_from_file_location")(moduleName, path.wstring());
	if (spec.is_none() || spec.attr("loader").is_none()) {
		throw std::runtime_error("Cannot create Python module from the plugin path");
	}
	const auto mod = util.attr("module_from_spec")(spec);
	modules[moduleName] = mod;
	spec.attr("loader").attr("exec_module")(mod);

	const auto info = mod.attr("plugin_info")().cast<py::dict>();
	auto d = PluginData{
		.name = info["name"].cast<std::string>(),
		.description = info["description"].cast<std::string>(),
		.modulePath = path.string(),
	};
	if (d.name.empty() || info["moduleName"].cast<std::string>().empty()) {
		throw py::value_error("Expected non-empty name and moduleName in plugin_info()");
	}
	// This code was altered by a generative model
	auto hooks = PLE::LoadPythonHooks(mod);
	// End of altered AI code
	auto set_func = mod.attr("internalSetup").cast<std::function<PLEFunSetup>>();
	auto loop_func = mod.attr("internalLoop").cast<std::function<PLEFunLoop>>();
	auto func4 = mod.attr("doReturnIsOnline").cast<std::function<PLEFunIsOnline>>();
	auto func6 = PLE::MakePythonDrawGui(mod.attr("doDrawGUI"));
	// This code was altered by a generative model
	auto &func = hooks.filter;
	auto &func2 = hooks.prepareMessage;
	auto &func5 = hooks.excludeDeletion;
	auto &func7 = hooks.drawPopup;
	auto &func8 = hooks.widgetEvent;
	auto &func9 = hooks.historyItem;
	auto &func10 = hooks.response;
	auto &func11 = hooks.proxyResponse;
	auto &func12 = hooks.request;
	auto &func13 = hooks.proxyRequest;
	// End of altered AI code

	auto &app = Core::App();
	const auto session = app.maybePrimarySession();
	// This code was altered by a generative model
	PLE::SetupPythonContext(mod, app, session, &AddToQueue);
	// End of altered AI code
	LOG_DEBUG("%sShared memory pointers successfully!\n", dllPath.c_str());
	if (set_func) {
		LOG_DEBUG("%sExec-ing setup..\n", dllPath.c_str());
		set_func();
	}

	if (func8 != NULL) {
		d.hooksList += "Can modify UI (RPWidget) \n";
		LOG_DEBUG(std::string(dllPath + "Got RPWidget Event Hook!\n").c_str());
		Ui::RegisterEventHook(std::move(func8));
	}

	if (func != NULL) {
		FunctionsOnFilter.push_back(func);
		d.hooksList += "Shared filters hook (can filter out messages before shared filters) \n";
		LOG_DEBUG(std::string(dllPath + "Got shared filters function handle!\n").c_str());
	}
	if (func2 != NULL) {
		FunctionsOnPrepare.push_back(func2);
		d.hooksList += "Message preparation hook (can intercept your messages, and change them on send time) \n";
		LOG_DEBUG(std::string(dllPath + "Got message preparation function handle!\n").c_str());
	}
	if (func4 != NULL) {
		FunctionsOnIsOnline.push_back(func4);
		d.hooksList += "Online hook (can modify your online state) \n";
		LOG_DEBUG(std::string(dllPath + "Got online function handle!\n").c_str());
	}
	if (func5 != NULL) {
		FunctionsExcludeDeleted.push_back(func5);
		d.hooksList += "Exclude deletion hook (can exclude messages out of \"save deleted\") \n";
		LOG_DEBUG(std::string(dllPath + "Got InternalExcludeDeletion function handle!\n").c_str());
	}
	if (func6 != NULL) {
		FunctionsDrawGUI.push_back(func6);
		d.hooksList += "Can draw GUI \n";
		d.drawGUI = func6;
		LOG_DEBUG(std::string(dllPath + "Got DrawGUI function handle!\n").c_str());
	}
	if (func7 != NULL) {
		FunctionsDrawPopup.push_back(func7);
		d.hooksList += "Can add popup items \n";
		d.drawPopupItem = func7;
		LOG_DEBUG(std::string(dllPath + "Got Popup Item function handle!\n").c_str());
	}
	if (func9 != NULL) {
		FunctionsOnHI.push_back(func9);
		d.hooksList += "Can read and modify messages at render \n";
		LOG_DEBUG(std::string(dllPath + "Got HistoryItem Hook!\n").c_str());
	}
	if (func10 != NULL) {
		FunctionsOnMTP.push_back(func10);
		d.hooksList += "Can read every MTProto response (all user data)\n";
		LOG_DEBUG(std::string(dllPath + "Got MTProto tap hook!\n").c_str());
	}
	if (func11 != NULL) {
		FunctionsOnMTPMM.push_back(func11);
		d.hooksList += "Can modify MTProto responses (and client behaviour)\n";
		LOG_DEBUG(std::string(dllPath + "Got MTProto middleman hook!\n").c_str());
	}
	if (func12 != NULL) {
		FunctionsOnMTPR.push_back(func12);
		d.hooksList += "Can read every MTProto request (all user data)\n";
		LOG_DEBUG(std::string(dllPath + "Got MTProto request tap hook!\n").c_str());
	}
	if (func13 != NULL) {
		FunctionsOnMTPRMM.push_back(func13);
		d.hooksList += "Can modify MTProto requests (and client behaviour)\n";
		LOG_DEBUG(std::string(dllPath + "Got MTProto requests middleman hook!\n").c_str());
	}
	// This code was altered by a generative model
	if (hooks.audio) {
		Webrtc::RegisterAudioHook(std::move(hooks.audio));
		d.hooksList += "Can access captured audio frames \n";
	}
	if (hooks.video) {
		Webrtc::RegisterVideoHook(std::move(hooks.video));
		d.hooksList += "Can access presented video frames \n";
	}
	// End of altered AI code
	d.usesHooks = !d.hooksList.empty();
	if (set_func) {
		d.hooksList += "Has Setup function (will run once on startup) \n";
	}
	if (loop_func) {
		d.hooksList += "Has Loop function (will run in a loop) \n";
	}
	pluginsData.push_back(std::move(d));
	registered = true;

	if (loop_func) {
		LOG_DEBUG("%sExec-ing loop..\n", dllPath.c_str());
		std::thread([loop = std::move(loop_func)] {
			try {
				while (true) {
					loop();
				}
			} catch (const std::exception &error) {
				LOG_ERROR("Plugin loop failed: %s\n", error.what());
			}
		}).detach();
	}
}

void ReportPythonError(const std::string &prefix, const std::string &error) {
	const auto message = prefix + error;
	LOG_ERROR("%s\n", message.c_str());
	const auto text = QString::fromStdString(message).toStdWString();
	MessageBoxW(nullptr, text.c_str(), L"Python plugin error", MB_OK | MB_ICONERROR);
}

} // namespace

void processPython(std::string dll) {
	const auto dllPath = "[py][" + dll + "] ";
	try {
		static auto started = std::once_flag();
		std::call_once(started, [] {
			py::initialize_interpreter(false, 0, nullptr, false);
			PyEval_SaveThread();
		});
	} catch (const std::exception &error) {
		ReportPythonError(dllPath, error.what());
		return;
	}

	const auto gil = py::gil_scoped_acquire();
	auto error = std::string();
	try {
		py::module_::import("ayu_tl");
		const auto modules = py::module_::import("sys").attr("modules").cast<py::dict>();
		static auto nextModule = uint64(0);
		const auto name = py::str("_ayugram_plugin_" + std::to_string(++nextModule));
		auto registered = false;
		try {
			RunPythonPlugin(dll, dllPath, modules, name, registered);
		} catch (...) {
			if (!registered && PyDict_DelItem(modules.ptr(), name.ptr()) == -1) {
				PyErr_Clear();
			}
			throw;
		}
		return;
	} catch (const std::exception &exception) {
		error = exception.what();
	}
	const auto release = py::gil_scoped_release();
	ReportPythonError(dllPath, error);
}


namespace {

void RunPythonPlugin(
		const std::string &dll,
		const std::string &dllPath,
		const py::dict &modules,
		const py::str &moduleName,
		bool &registered) {
	const auto path = std::filesystem::absolute(std::filesystem::path(dll));
	const auto util = py::module_::import("importlib.util");
	const auto spec = util.attr("spec_from_file_location")(moduleName, path.wstring());
	if (spec.is_none() || spec.attr("loader").is_none()) {
		throw std::runtime_error("Cannot create Python module from the plugin path");
	}
	const auto mod = util.attr("module_from_spec")(spec);
	modules[moduleName] = mod;
	spec.attr("loader").attr("exec_module")(mod);

	const auto info = mod.attr("plugin_info")().cast<py::dict>();
	auto d = PluginData{
		.name = info["name"].cast<std::string>(),
		.description = info["description"].cast<std::string>(),
		.modulePath = path.string(),
	};
	if (d.name.empty() || info["moduleName"].cast<std::string>().empty()) {
		throw py::value_error("Expected non-empty name and moduleName in plugin_info()");
	}
	// This code was altered by a generative model
	auto hooks = PLE::LoadPythonHooks(mod);
	// End of altered AI code
	auto set_func = mod.attr("internalSetup").cast<std::function<PLEFunSetup>>();
	auto loop_func = mod.attr("internalLoop").cast<std::function<PLEFunLoop>>();
	auto func4 = mod.attr("doReturnIsOnline").cast<std::function<PLEFunIsOnline>>();
	auto func6 = PLE::MakePythonDrawGui(mod.attr("doDrawGUI"));
	// This code was altered by a generative model
	auto &func = hooks.filter;
	auto &func2 = hooks.prepareMessage;
	auto &func5 = hooks.excludeDeletion;
	auto &func7 = hooks.drawPopup;
	auto &func8 = hooks.widgetEvent;
	auto &func9 = hooks.historyItem;
	auto &func10 = hooks.response;
	auto &func11 = hooks.proxyResponse;
	auto &func12 = hooks.request;
	auto &func13 = hooks.proxyRequest;
	// End of altered AI code

	auto &app = Core::App();
	const auto session = app.domain().accounts().empty()
		? nullptr
		: app.activeAccount().maybeSession();
	// This code was altered by a generative model
	PLE::SetupPythonContext(mod, app, session, &AddToQueue);
	// End of altered AI code
	LOG_DEBUG("%sShared memory pointers successfully!\n", dllPath.c_str());
	if (set_func) {
		LOG_DEBUG("%sExec-ing setup..\n", dllPath.c_str());
		set_func();
	}

	if (func8 != NULL) {
		d.hooksList += "Can modify UI (RPWidget) \n";
		LOG_DEBUG(std::string(dllPath + "Got RPWidget Event Hook!\n").c_str());
		Ui::PLEEventHooks.push_back(func8);
	}

	if (func != NULL) {
		FunctionsOnFilter.push_back(func);
		d.hooksList += "Shared filters hook (can filter out messages before shared filters) \n";
		LOG_DEBUG(std::string(dllPath + "Got shared filters function handle!\n").c_str());
	}
	if (func2 != NULL) {
		FunctionsOnPrepare.push_back(func2);
		d.hooksList += "Message preparation hook (can intercept your messages, and change them on send time) \n";
		LOG_DEBUG(std::string(dllPath + "Got message preparation function handle!\n").c_str());
	}
	if (func4 != NULL) {
		FunctionsOnIsOnline.push_back(func4);
		d.hooksList += "Online hook (can modify your online state) \n";
		LOG_DEBUG(std::string(dllPath + "Got online function handle!\n").c_str());
	}
	if (func5 != NULL) {
		FunctionsExcludeDeleted.push_back(func5);
		d.hooksList += "Exclude deletion hook (can exclude messages out of \"save deleted\") \n";
		LOG_DEBUG(std::string(dllPath + "Got InternalExcludeDeletion function handle!\n").c_str());
	}
	if (func6 != NULL) {
		FunctionsDrawGUI.push_back(func6);
		d.hooksList += "Can draw GUI \n";
		d.drawGUI = func6;
		LOG_DEBUG(std::string(dllPath + "Got DrawGUI function handle!\n").c_str());
	}
	if (func7 != NULL) {
		FunctionsDrawPopup.push_back(func7);
		d.hooksList += "Can add popup items \n";
		d.drawPopupItem = func7;
		LOG_DEBUG(std::string(dllPath + "Got Popup Item function handle!\n").c_str());
	}
	if (func9 != NULL) {
		FunctionsOnHI.push_back(func9);
		d.hooksList += "Can read and modify messages at render \n";
		LOG_DEBUG(std::string(dllPath + "Got HistoryItem Hook!\n").c_str());
	}
	if (func10 != NULL) {
		FunctionsOnMTP.push_back(func10);
		d.hooksList += "Can read every MTProto response (all user data)\n";
		LOG_DEBUG(std::string(dllPath + "Got MTProto tap hook!\n").c_str());
	}
	if (func11 != NULL) {
		FunctionsOnMTPMM.push_back(func11);
		d.hooksList += "Can modify MTProto responses (and client behaviour)\n";
		LOG_DEBUG(std::string(dllPath + "Got MTProto middleman hook!\n").c_str());
	}
	if (func12 != NULL) {
		FunctionsOnMTPR.push_back(func12);
		d.hooksList += "Can read every MTProto request (all user data)\n";
		LOG_DEBUG(std::string(dllPath + "Got MTProto request tap hook!\n").c_str());
	}
	if (func13 != NULL) {
		FunctionsOnMTPRMM.push_back(func13);
		d.hooksList += "Can modify MTProto requests (and client behaviour)\n";
		LOG_DEBUG(std::string(dllPath + "Got MTProto requests middleman hook!\n").c_str());
	}
	// This code was altered by a generative model
	if (hooks.audio) {
		Webrtc::RegisterAudioHook(std::move(hooks.audio));
		d.hooksList += "Can access captured audio frames \n";
	}
	if (hooks.video) {
		Webrtc::RegisterVideoHook(std::move(hooks.video));
		d.hooksList += "Can access presented video frames \n";
	}
	// End of altered AI code
	d.usesHooks = !d.hooksList.empty();
	if (set_func) {
		d.hooksList += "Has Setup function (will run once on startup) \n";
	}
	if (loop_func) {
		d.hooksList += "Has Loop function (will run in a loop) \n";
	}
	pluginsData.push_back(std::move(d));
	registered = true;

	if (loop_func) {
		LOG_DEBUG("%sExec-ing loop..\n", dllPath.c_str());
		const auto release = py::gil_scoped_release();
		while (true) {
			loop_func();
		}
	}
}

void ReportPythonError(const std::string &prefix, const std::string &error) {
	const auto message = prefix + error;
	LOG_ERROR("%s\n", message.c_str());
	const auto text = QString::fromStdString(message).toStdWString();
	MessageBoxW(nullptr, text.c_str(), L"Python plugin error", MB_OK | MB_ICONERROR);
}

} // namespace

void processPython(std::string dll) {
	const auto dllPath = "[py][" + dll + "] ";
	try {
		static auto started = std::once_flag();
		std::call_once(started, [] {
			py::initialize_interpreter(false, 0, nullptr, false);
			PyEval_SaveThread();
		});
	} catch (const std::exception &error) {
		ReportPythonError(dllPath, error.what());
		return;
	}

	const auto gil = py::gil_scoped_acquire();
	auto error = std::string();
	try {
		py::module_::import("ayu_tl");
		const auto modules = py::module_::import("sys").attr("modules").cast<py::dict>();
		static auto nextModule = uint64(0);
		const auto name = py::str("_ayugram_plugin_" + std::to_string(++nextModule));
		auto registered = false;
		try {
			RunPythonPlugin(dll, dllPath, modules, name, registered);
		} catch (...) {
			if (!registered && PyDict_DelItem(modules.ptr(), name.ptr()) == -1) {
				PyErr_Clear();
			}
			throw;
		}
		return;
	} catch (const std::exception &exception) {
		error = exception.what();
	}
	const auto release = py::gil_scoped_release();
	ReportPythonError(dllPath, error);
}

inline void pushRequests(std::string req) {
	std::lock_guard lock(mtbf.mutex);
	size_t total = mtbf.hexedRequests.capacity() * sizeof(std::string);
	for (const auto& s : mtbf.hexedRequests) {
		if (s.size() > 0) {
			total += s.capacity() + 1;
		}
	}
	if (mtbf.hexedRequests.size() > 16384 || total > 2048*1024*1024) { // limit the number of requests to avoid memory issues, 2gb max, 16k requests max in response
		mtbf.hexedRequests.clear();
	}
	mtbf.hexedRequests.push_back(std::move(req));
}

void processReqMTP(const MTP::details::SerializedRequest req) {
	pushRequests("REQ;" + req._data->toHexString().toStdString() + ";" + std::to_string(req.getMsgId()) + ";" + std::to_string(req.getSeqNo()));
}

void processReqMTPRes(const MTP::Response response, uintptr_t guard, uintptr_t instance, bool main) {
	QByteArray bytes;
	bytes.reserve(response.reply.size());
	for (qint32 value : response.reply)
		bytes.append(static_cast<char>(value));
	pushRequests("RESP;" + QString::fromLatin1(bytes.toHex().toUpper()).toStdString() + ";" + std::to_string(response.requestId) + ";" + std::to_string(response.outerMsgId));
}

void listenHTTP() {
	FunctionsOnMTPR.push_back(&processReqMTP);
	FunctionsOnMTP.push_back(&processReqMTPRes);
	MixedServer ms;

	char cert[1025]{};
	GetEnvironmentVariableA("AYUPL_SSL_CERT", cert, sizeof(cert));
	char key[1025]{};
	GetEnvironmentVariableA("AYUPL_SSL_KEY", key, sizeof(key));
	char host[128]{};
	GetEnvironmentVariableA("AYUPL_HOST", host, sizeof(host));
	char port[8]{};
	GetEnvironmentVariableA("AYUPL_PORT", port, sizeof(port));
	int portx = atoi(port);
	bool val = portx >= 1 && portx < 65535;
	if (!val) {
		LOG_WARN("Port is not specified, API is disabled\r\n");
		return;
	}

	ms.Init(host, cert, key);
	
	ms.Get("/api/ping",
		[](const httplib::Request&, httplib::Response& res)
		{ res.set_content(OKResponse(), "application/json"); });

	ms.Get("/api/events/updates",
		[](const httplib::Request& req, httplib::Response& res)
		{ 
			std::string ua = getUA(req);
			bool good = IsTrustedUA(ua, TypeTrust::events);
			unsigned long long sinceLastSend = (GetTickCount64()/1000);
			unsigned long long initTime = (GetTickCount64()/1000);
			if (good) {
				res.set_chunked_content_provider(
					"application/octet-stream",
					[initTime, sinceLastSend](size_t, httplib::DataSink& sink) mutable {
						std::lock_guard lock(mtbf.mutex);
						auto rs = std::string();
						auto separator = "";
						for (const auto& request : mtbf.hexedRequests) {
							rs += separator;
							rs += request;
							separator = "\r\n";
						}
						rs += "\r\n␄\r\n";

						if (mtbf.hexedRequests.size() != 0) {
							sinceLastSend = (GetTickCount64() / 1000);
							sink.write(rs.data(), rs.size());
							mtbf.hexedRequests.clear();
							return true;
						}

						if (sinceLastSend - initTime > 300) {
							std::string response = "␃timeout␃\r\n␃\r\n";
							sink.write(response.data(), response.size());
							sink.done();
							return false;
						}
						return true;
					}
				);
			}
		});

	ms.Get("/api/runtime/setPolling",
		[](const httplib::Request& req, httplib::Response& res)
		{
			std::string ua = getUA(req);
			std::vector<ns::SimplifiedTGAccount> accs_2;
			bool good = IsTrustedUA(ua, TypeTrust::runtime);
			if (good && memHelper.isEnabled) {
				int r = std::stoi(req.get_param_value("rate"));
				r = r <= 10 ? 10 : r;
				pollingRate = r;
			}
			res.set_content(
				OKResponse(good,
					good ? (memHelper.isEnabled ? "" : "Nobody's updating MemHelper, though.") : "User rejected trust elevation request.",
					good ? uintToJSON((uintptr_t)&memHelper) : "null"),
				"application/json");
		});

	ms.Get("/api/runtime/load",
		[](const httplib::Request& req, httplib::Response& res)
		{
			std::string ua = getUA(req);
			std::vector<ns::SimplifiedTGAccount> accs_2;
			bool good = IsTrustedUA(ua, TypeTrust::runtime);
			if (good) {
				loadMem();
				std::string libName = req.get_param_value("name");
				std::thread t(processDLL, libName);
				t.detach();
			}
			res.set_content(OKResponse(good,
				good ? "" : "User rejected trust elevation request.",
				good ? uintToJSON((uintptr_t)&memHelper) : "null"),
				"application/json");
		});

	ms.Get("/api/runtime/export",
		[](const httplib::Request& req, httplib::Response& res)
		{
			std::string ua = getUA(req);
			std::vector<ns::SimplifiedTGAccount> accs_2;
			bool good = IsTrustedUA(ua, TypeTrust::runtime);
			if (good) {
				loadMem();
			}
			res.set_content(OKResponse(good,
				good ? "" : "User rejected trust elevation request.",
				good ? uintToJSON((uintptr_t)&memHelper) : "null"),
				"application/json");
		});

	ms.Get("/api/session/get",
		[](const httplib::Request& req, httplib::Response& res)
		{
			std::string ua = getUA(req);
			std::vector<ns::SimplifiedTGAccount> accs_2;
			bool good = IsTrustedUA(ua, TypeTrust::session);
			if (good) {
				for (const auto& [index, account] : Core::App().domain().accounts()) {
					if (!account->sessionExists()) {
						continue;
					}
					auto session = &account->session();
					auto userdata = session->user().get();
					auto keylist = session->mtp().getKeysForWrite();
					auto dcid = session->mainDcId();
					std::string hexedKey = "";
					for (int ii = 0; ii < keylist.size(); ii++) {
						if (keylist.at(ii)->dcId() == dcid) {
							hexedKey = to_hex_string(keylist.at(ii)->data());
						}
					}
					ns::SimplifiedTGAccount a{ index,
											  hexedKey,
											  dcid,
											  session->userPeerId().value & UserId::kShift,
											  userdata->username().toStdString(),
											  userdata->firstName.toStdString(),
											  userdata->lastName.toStdString() };
					accs_2.push_back(a);
				}
			}
			json response = accs_2;
			res.set_content(
				OKResponse(good, good ? "" : "User rejected trust elevation request.", good ? response.dump() : "null"),
				"application/json");
		});
	ms.Listen(val ? portx : 8080);
}

void loadKnownPlugins() {
	LOG_INFO("Sleeping for 1s, then loading the plugins..\n\n");
	Sleep(1000);
	while (!Core::IsAppLaunched() || !Core::App().wasRan) {
		LOG_INFO("Application was not loaded yet. Waiting more..\n");
		Sleep(1000);
	}
	const auto folder = QDir(QString::fromStdString(getPLFolder()));
	QDir().mkpath(folder.absolutePath());
	const auto files = folder.entryInfoList(
		{ u"*.dll"_q, u"*.py"_q },
		QDir::Files | QDir::Readable | QDir::NoSymLinks,
		QDir::Name);
	if (files.isEmpty()) {
		return;
	}
	QApplication::setStyle(new PluginProxyStyle());
	
	for (auto b : fileNames) {
		if(b.ends_with(".dll")==false && b.ends_with(".py") == false){
			LOG_WARN((std::string("Skipping ") + b + std::string(", since it's not a DLL.\n")).c_str());
			continue;
		}
		LOG_INFO((std::string("Loading ") + b + std::string("\n")).c_str());
		std::thread t((!b.ends_with(".py") ? processDLL : processPython), b);
		t.detach();
	}
}

void onMainThread() {
	while (true) {
		std::function<void()> task;
		{
			std::unique_lock<std::mutex> lock(queueMutex);
			cv.wait(lock, [] {
				return !MainQueue.empty();
			});

			task = MainQueue.front();
			MainQueue.pop();
		}

		if (task) {
			dispatchToMainThread(task); // thanks AlexeyZavar! 
		}
	}
}

void MainInject() {

	if (getenv("AYUPL_CONSOLE") != nullptr && std::string(getenv("AYUPL_CONSOLE"))=="1") {
		AllocConsole();
		SetConsoleTitleA("AyuGram Plugin Engine by Pomorgite");
		typedef struct
		{
			char* _ptr;
			int _cnt;
			char* _base;
			int _flag;
			int _file;
			int _charbuf;
			int _bufsiz;
			char* _tmpfname;
		} FILE_COMPLETE;
		*(FILE_COMPLETE*)stdout =
			*(FILE_COMPLETE*)_fdopen(_open_osfhandle(reinterpret_cast<intptr_t>(GetStdHandle(STD_OUTPUT_HANDLE)), _O_TEXT), "w");
		*(FILE_COMPLETE*)stderr =
			*(FILE_COMPLETE*)_fdopen(_open_osfhandle(reinterpret_cast<intptr_t>(GetStdHandle(STD_ERROR_HANDLE)), _O_TEXT), "w");
		*(FILE_COMPLETE*)stdin =
			*(FILE_COMPLETE*)_fdopen(_open_osfhandle(reinterpret_cast<intptr_t>(GetStdHandle(STD_INPUT_HANDLE)), _O_TEXT), "r");
		setvbuf(stdout, NULL, _IONBF, 0);
		setvbuf(stderr, NULL, _IONBF, 0);
		setvbuf(stdin, NULL, _IONBF, 0);
	}
	logger_initFileLogger("logs/log.txt", 1024 * 8192, 5);
	logger_initConsoleLogger(stdout);
	logger_setLevel(LogLevel_DEBUG);
	LOG_INFO("Plugin engine is loading.\n\n");

	std::thread(loadKnownPlugins).detach();
	std::thread(listenHTTP).detach();
	std::thread(updIsOnline).detach();
	std::thread(onMainThread).detach();
}
