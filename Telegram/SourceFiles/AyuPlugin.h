#pragma once
#include <history\history.h>
#include <ayu/ui/settings/ayu_builder.h>
#include <settings/settings_builder.h>
#include <plengine/settings/settings_plugins.h>
#include <plengine/helpers/PseudoPopup.h>
#include <history\view\history_view_context_menu.h>
#include <ui\widgets\popup_menu.h>
#include <cstdint>

#ifdef AYUPLUGIN
#define EXTERN_DLL_EXPORT extern "C" __declspec(dllexport)
#endif


/*
Emil Kh, AKA Pomorgite - t.me/Pomorgite // pmrgt.com
AyuGram Plugin engine, 2026 // t.me/ayuplugg
Follows GNU GPL v3 and Telegram Desktop licensing.
*/

typedef void (*ExAddToQueue)(const std::function<void()> &func);

struct MemData
{
	uintptr_t applicationAddr;
	uintptr_t activeUserPtr;
	uintptr_t activeSessionPtr;
	ExAddToQueue addToQueue;
};

struct AyuPlugin
{
	wchar_t name[128];
	wchar_t description[255];
	wchar_t moduleName[128];
	MemData memData;
};

enum FilteredState
{
	NoMatch,
	Filtered,
	RejectFurtherFiltering
};


#ifndef AYUPLUGIN

typedef void (PLEFunMemSetup)(MemData md); // for python plugins
typedef void (PLEFunSetup)(void);
typedef void (PLEFunLoop)(void);
typedef FilteredState(PLEFunDoFilterHistoryItem)(HistoryItem*);
typedef bool (PLEFunExcludeDeletion)(HistoryItem*);
typedef bool (PLEFunHIConstructor)(HistoryItem* hi, History* h, MsgId id, const MTPDmessage& data, MessageFlags localFlags);
typedef void (PLEFunDoPreProcessMessage)(std::string* in, std::string* out);
typedef void (PLEFunLegacyDoPreProcessMessage)(char* in, char* out);

typedef bool (PLEFunMTPRequestMiddleman)(MTP::details::SerializedRequest* rewriteable_request); // middleman, can rewrite requests
typedef void (PLEFunMTPRequestHandler)(const MTP::details::SerializedRequest request); // can only read 'em

typedef bool (PLEFunMTPResponseMiddleman)(MTP::Response* rewriteable_response, uintptr_t guard, uintptr_t instance, bool main); // middleman, can rewrite responses ; guard, instance is ptr to QPointer<Instance>; reinterpret_cast it back in code
typedef void (PLEFunMTPResponseHandler)(const MTP::Response, uintptr_t guard, uintptr_t instance, bool main); // guard, instance is ptr to QPointer<Instance>; reinterpret_cast it back in code

typedef void (PLEFunDrawPopupItem)(Ui::PseudoPopup* popupMenu, HistoryItem* i);
typedef void (PLEFunDrawGUI)(Settings::Builder::SectionBuilder& builder, Settings::AyuBuilder::AyuSectionBuilder& ayu, Settings::PLEPlugins* ple);
typedef bool (PLEFunIsOnline)(void);
typedef AyuPlugin* (PLEInternalPluginInfo)();
#endif

typedef void (*InternalSetup)(void);
typedef void (*InternalLoop)(void);
typedef FilteredState (*InternalDoFilterHistoryItem)(HistoryItem *);
typedef bool (*InternalExcludeDeletion)(HistoryItem *);
typedef bool (*InternalHIConstructor)(HistoryItem* hi, History* h, MsgId id, const MTPDmessage& data, MessageFlags localFlags);
typedef void (*InternalDoPreProcessMessage)(std::string *in, std::string* out);
typedef void (*InternalLegacyDoPreProcessMessage)(char* in, char* out);

typedef bool (*InternalMTPRequestMiddleman)(MTP::details::SerializedRequest* rewriteable_request); // middleman, can rewrite requests
typedef void (*InternalMTPRequestHandler)(const MTP::details::SerializedRequest request); // can only read 'em

typedef bool (*InternalMTPResponseMiddleman)(MTP::Response* rewriteable_response, uintptr_t guard, uintptr_t instance, bool main); // middleman, can rewrite responses ; guard, instance is ptr to QPointer<Instance>; reinterpret_cast it back in code
typedef void (*InternalMTPResponseHandler)(const MTP::Response, uintptr_t guard, uintptr_t instance, bool main); // guard, instance is ptr to QPointer<Instance>; reinterpret_cast it back in code

typedef void (*InternalDrawPopupItem)(Ui::PseudoPopup* popupMenu, HistoryItem* i);
typedef void (*InternalDrawGUI)(Settings::Builder::SectionBuilder& builder, Settings::AyuBuilder::AyuSectionBuilder& ayu, Settings::PLEPlugins* ple);
typedef bool (*InternalIsOnline)(void);

#ifdef AYUPLUGIN // fuck msvc i hate it stop making me write this shit please, i just want to export a function and not have to write this shit every time, fuck you msvc, i hate you, i hate your guts, i hate your mother, i hate your father, i hate your sister, i hate your brother, i hate your dog, i hate your cat, i hate your hamster, i hate your fish, i hate your bird, i hate your lizard, i hate your snake, i hate your turtle, i hate your frog, i hate your toad, i hate your newt, i hate your salamander, i hate your axolotl, i hate your caecilian, i hate your amphisbaenian, i hate your tuatara, i hate your crocodile, i hate your alligator, i hate your caiman, i hate your gharial, i hate your komodo dragon, i hate your iguana, i hate your chameleon, i hate your gecko, i hate your skink, i hate your monitor lizard
// webrtc
typedef void (*PluginAudioHandler)(Webrtc::details::AudioDeviceOpenAL::Data*, Webrtc::details::AudioDeviceOpenAL*);
typedef void (*PluginVideoHandler)(Webrtc::VideoTrack::Sink::FrameForDecode*, Webrtc::VideoTrack::Sink*);
#endif


typedef AyuPlugin *(*InternalPluginInfo)();
