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
#pragma once

#include <functional>

#include "AyuPlugin.h"
#include "ui/PLEHooks.h"
#include "webrtc/PLEHooks.h"

namespace pybind11 {
class module_;
class object;
} // namespace pybind11

namespace Core {
class Application;
} // namespace Core

namespace Main {
class Session;
} // namespace Main

namespace PLE {

struct PythonHooks {
	std::function<PLEFunDoFilterHistoryItem> filter;
	std::function<PLEFunExcludeDeletion> excludeDeletion;
	std::function<PLEFunHIConstructor> historyItem;
	std::function<PLEFunDoPreProcessMessage> prepareMessage;
	std::function<PLEFunDrawPopupItem> drawPopup;
	std::function<Ui::PluginEventHandlerNotptr> widgetEvent;
	std::function<PLEFunMTPRequestHandler> request;
	std::function<PLEFunMTPRequestMiddleman> proxyRequest;
	std::function<PLEFunMTPResponseHandler> response;
	std::function<PLEFunMTPResponseMiddleman> proxyResponse;
	std::function<Webrtc::PluginAudioHandlerNP> audio;
	std::function<Webrtc::PluginVideoHandlerNP> video;
};

void RegisterPythonHooks(pybind11::module_ &module);
[[nodiscard]] PythonHooks LoadPythonHooks(const pybind11::object &module);
void SetupPythonContext(
	const pybind11::object &module,
	Core::Application &application,
	Main::Session *session,
	ExAddToQueue queue);

} // namespace PLE
