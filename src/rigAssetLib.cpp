#include "rigAssetLib.h"

#include "core/pack/PackRegistry.h"

#include <memory>
#include <spdlog/spdlog.h>

namespace rigkit {

rigAssetLib::rigAssetLib() : IPack("rigAssetLib") {}

bool rigAssetLib::init() {
	spdlog::info("[rigAssetLib] init");
	return true;
}

void rigAssetLib::setup() {
	spdlog::info("[rigAssetLib] setup");
}

} // namespace rigkit

namespace {
struct rigAssetLibRegistrar {
	rigAssetLibRegistrar() {
		rigkit::PackRegistry::instance().addFactory("rigAssetLib", []() {
			return std::shared_ptr<rigkit::IPack>(std::make_shared<rigkit::rigAssetLib>());
		});
	}
};
static rigAssetLibRegistrar rigAssetLib_auto_reg;
} // namespace
