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

namespace pybind11 {
class module_;
class object;
} // namespace pybind11

namespace Settings {
class PLEPlugins;
namespace Builder {
class SectionBuilder;
} // namespace Builder
namespace AyuBuilder {
class AyuSectionBuilder;
} // namespace AyuBuilder
} // namespace Settings

namespace PLE {

void RegisterPythonUi(pybind11::module_ &module);

[[nodiscard]] std::function<void(
	Settings::Builder::SectionBuilder&,
	Settings::AyuBuilder::AyuSectionBuilder&,
	Settings::PLEPlugins*)> MakePythonDrawGui(const pybind11::object &handler);

} // namespace PLE
