#pragma once

#include "core/pack/IPack.h"

namespace rigkit {

/**
 * @brief Offline asset catalog pack. Data and file ops only.
 */
class rigAssetLib : public IPack {
  public:
	rigAssetLib();
	bool init() override;
	void setup() override;
};

} // namespace rigkit
