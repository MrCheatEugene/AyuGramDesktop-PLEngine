#pragma once

/*
Emil Kh, AKA Pomorgite - t.me/Pomorgite // pmrgt.com
AyuGram Plugin engine, 2026 // t.me/ayuplugg
Follows GNU GPL v3 and Telegram Desktop licensing.
*/

#include <vector>
#include <AyuPlugin.h>
#include <AyuPlugin.QT.h>

struct TrustedUAs
{
	std::vector<std::string> runtime;
	std::vector<std::string> session;
	std::vector<std::string> events; // todo
};

struct PluginData {
	std::string name;
	std::string description;
	std::string modulePath;
	bool usesHooks = false;
	std::string hooksList;
	std::function < PLEFunDrawGUI> drawGUI = nullptr;
	std::function<PLEFunDrawPopupItem> drawPopupItem = nullptr;
};

struct MTBuffer {
	std::vector<std::string> hexedRequests;
	std::mutex mutex;
};

inline extern MTBuffer mtbf {};

inline extern std::vector<PluginStylist*> ClassesOnStyle{};
inline extern std::vector< std::function<PLEFunDoFilterHistoryItem>> FunctionsOnFilter{};
inline extern std::vector< std::function<PLEFunDoPreProcessMessage>> FunctionsOnPrepare{};
inline extern std::vector< std::function<PLEFunLegacyDoPreProcessMessage>> FunctionsOnPrepare_Legacy{};
inline extern std::vector< std::function<PLEFunHIConstructor>> FunctionsOnHI{};
inline extern std::vector< std::function<PLEFunMTPResponseHandler>> FunctionsOnMTP{};
inline extern std::vector< std::function<PLEFunMTPResponseMiddleman>> FunctionsOnMTPMM{};

inline extern std::vector< std::function<PLEFunMTPRequestHandler>> FunctionsOnMTPR{};
inline extern std::vector< std::function<PLEFunMTPRequestMiddleman>> FunctionsOnMTPRMM{};

inline extern std::vector< std::function<PLEFunIsOnline>> FunctionsOnIsOnline{};
inline extern std::vector< std::function<PLEFunExcludeDeletion>> FunctionsExcludeDeleted{};
inline extern std::vector< std::function<PLEFunDrawGUI>> FunctionsDrawGUI{};
inline extern std::vector< std::function<PLEFunDrawPopupItem>> FunctionsDrawPopup{};
inline extern std::vector<PluginData> pluginsData{};
inline extern TrustedUAs trusted{};