///
//@module LuaPlugin
//@author youneuoy
//@license GPL-3.0
#include "pch.h"
#include "luaPlugin.h"
#include "console.h"
#include "settlementConversionLvlSetter.h"
#include "stratModelsChange.h"
#include "gameHelpers.h"
#include "../../M2TWEOP Common/m2tweopConstData.h"
#include "character.h"
#include "settlement.h"
#include "characterRecord.h"
#include "faction.h"
#include "army.h"
#include "battle.h"
#include "campaign.h"
#include "campaignDb.h"
#include "cultures.h"
#include "developerMode.h"
#include "eopBuildings.h"
#include "fort.h"
#include "gameUi.h"
#include "graphicsD3D.h"
#include "mapImage.h"
#include "strategyMap.h"
#include "campaignAi.h"
#include "imgui/sol_ImGui.h"
#include "rebelFactions.h"
#include "graphicsEvents.h"

#include "eopVideos.h"
plugData::pDat plugData::data;
std::vector<std::string> luaPlugin::logS;
std::vector<std::string> luaPlugin::logCommands;

int initLuaPlugin(bool isReload)
{
	std::string luaFile = globals::dataS.modPath + R"(\eopData\eopScripts\luaPluginScript.lua)";
	sol::state* luaState = plugData::data.luaAll.init(luaFile, globals::dataS.modPath);
	plugData::data.luaAll.initCampaign();
	plugData::data.luaAll.initLuaEnums();
	plugData::data.luaAll.initCampaignDb();
	plugData::data.luaAll.initUnits();
	plugData::data.luaAll.initEopFbx();
	plugData::data.luaAll.initEop3dObjects();
	plugData::data.luaAll.initEopSounds();
	eopVideos::addToLua(*luaState);
	sol_ImGui::Init(*luaState);

	gameEvents::initEvents();
	if (luaState == nullptr)
	{
		MessageBoxA(nullptr, "LUA loading error!", "Error!", NULL);
		exit(0);
	}
	plugData::data.luaAll.addLegacy();
	plugData::data.luaAll.onPluginLoadF();

	if (isReload) {
		auto bMsg = ImGuiToast(ImGuiToastType_Info, 1000);
		bMsg.set_title("Restarted Lua plugin!");
		bMsg.set_content("");
		ImGui::InsertNotification(bMsg);
	}

	return 1;
}

void luaPlugin::loadLuaScript(std::string& luaFilePath)
{
	UINT defaultFlags = getLuaExceptionMessageBoxFlags();
	// This checks the syntax of the script, but does not execute it
	sol::load_result fileRes = luaState.load_file(luaFilePath);
	if (!fileRes.valid())
	{
		sol::error luaError = fileRes;
		gameHelpers::logStringGame(luaError.what());
		int result = MessageBoxA(nullptr, luaError.what(), "Lua syntax error!", defaultFlags);
		console::handleMessageBoxResult(result);
		return;
	}
	if (sol::protected_function_result result1 = fileRes(); !result1.valid())
	{
		sol::error luaError = result1;
		gameHelpers::logStringGame(luaError.what());
		int result = MessageBoxA(nullptr, luaError.what(), "Lua execution error!", defaultFlags);
		console::handleMessageBoxResult(result);
		return;
	}
}
void reloadLua()
{
	const std::string luaFile = globals::dataS.modPath + R"(\eopData\eopScripts\luaPluginScript.lua)";
	auto script = plugData::data.luaAll.luaState.load_file(luaFile);
	script();

	auto bMsg = ImGuiToast(ImGuiToastType_Info, 1000);
	bMsg.set_title("Reloaded Lua script!");
	bMsg.set_content("");
	ImGui::InsertNotification(bMsg);
}

//Print function
static int ourP(lua_State* l)
{
	const int n = lua_gettop(l);  /* number of arguments */
	lua_getglobal(l, "tostring");
	for (int i = 1; i <= n; i++) {
		std::string newS;
		lua_pushvalue(l, -1);  /* function to be called */
		lua_pushvalue(l, i);   /* value to print */
		lua_call(l, 1, 1);
		const char* s = lua_tostring(l, -1);  /* get result */
		if (s == nullptr)
			return luaL_error(l, LUA_QL("tostring") " must return a string to " LUA_QL("print"));
		if (i > 1)
			newS += '\t';
		newS += s;
		luaPlugin::logS.push_back(newS);
		lua_pop(l, 1);  /* pop result */
	}
	return 0;
}

void replaceAll2(std::string& s, const std::string& search, const std::string& replace) {
	for (size_t pos = 0; ; pos += replace.length())
	{
		pos = s.find(search, pos);
		if (pos == std::string::npos) break;

		s.erase(pos, search.length());
		s.insert(pos, replace);
	}
}

void luaPlugin::runScriptS(const std::string* script)
{	
	logS.emplace_back("\n== Output ==");
	sol::load_result scriptResult = luaState.load(*script);
	if (!scriptResult.valid()) {
		const sol::error luaError = scriptResult;
		logS.emplace_back("\n== Error ==\n");
		logS.emplace_back(luaError.what());
		return;
	}
	if (const sol::protected_function_result result = scriptResult(); !result.valid()) {
		const sol::error luaError = result;
		logS.emplace_back("\n== Error ==\n");
		logS.emplace_back(luaError.what());
	}	
}

bool luaPlugin::checkVar(const char* gName, int variable)
{
	if (sol::optional<int> scriptVar = luaState[gName])
		return scriptVar.value() == variable;
	return false;
}

struct M2TW
{
	
};

sol::state* luaPlugin::init(std::string& luaFilePath, std::string& modPath)
{
	struct
	{
		sol::table M2TWEOP;
		sol::usertype<M2TW> M2TW;
	}tables;
	
	luaState = {};
	luaPath = modPath + R"(\eopData\eopScripts)";
	luaState.open_libraries(sol::lib::base, sol::lib::package, sol::lib::coroutine, sol::lib::string, sol::lib::os, sol::lib::math, sol::lib::table, sol::lib::bit32, sol::lib::io, sol::lib::ffi, sol::lib::jit, sol::lib::debug);

	std::string packagePS = "package.path = '";
	packagePS += modPath;
	packagePS += R"(\eopData\eopScripts\?.lua;')";

	packagePS += "..'";
	packagePS += modPath;
	packagePS += R"(\eopData\eopScripts\redist\?.lua;'..package.path ;)";

	packagePS += "package.cpath = '";
	packagePS += modPath;
	packagePS += R"(\eopData\eopScripts\redist\?.dll;'..package.cpath ;)";


	std::string f = "\\";
	std::string r = "/";
	replaceAll2(packagePS, f, r);
	UINT defaultFlags = getLuaExceptionMessageBoxFlags();

	luaState["print"] = &ourP;
	if (auto funcResult = luaState.script(packagePS); !funcResult.valid())
	{
		sol::error luaError = funcResult;
		int result = MessageBoxA(nullptr, luaError.what(), "Lua package error!", defaultFlags);
		console::handleMessageBoxResult(result);
		return nullptr;
	}

	plugData::data.luaAll.loadLuaScript(luaFilePath);
	
	///M2TWEOP
	//@section m2tweopTable

	/***
	Basic M2TWEOP table

	@tfield getModPath getModPath
	@tfield getModFolderName getModFolderName
	@tfield toggleConsole toggleConsole
	@tfield reloadScript reloadScript
	@tfield restartLua restartLua
	@tfield toggleDeveloperMode toggleDeveloperMode
	@tfield saveGame saveGame
	@tfield copyFile copyFile
	@tfield getAncillary getAncillary
	@tfield getAncillaryByIndex getAncillaryByIndex
	@tfield getAncillaryCount getAncillaryCount
	@tfield getTrait getTrait
	@tfield getTraitByIndex getTraitByIndex
	@tfield getTraitCount getTraitCount
	@tfield setExpandedString setExpandedString
	@tfield getExpandedString getExpandedString
	@tfield setStratString setStratString
	@tfield getStratString getStratString
	@tfield getPhalanxOptions getPhalanxOptions
	@tfield getGameVersion getGameVersion
	@tfield setPerfectSpy setPerfectSpy
	@tfield getLocalFactionID getLocalFactionID
	@tfield getPluginPath  getPluginPath
	@tfield loadTexture loadTexture
	@tfield unloadTexture unloadTexture
	@tfield setAncillariesLimit setAncillariesLimit
	@tfield unlockGameConsoleCommands unlockGameConsoleCommands
	@tfield setMaxBgSize setMaxBgSize
	@tfield setMinBgSize setMinBgSize
	@tfield setExtraLeaderSoldiers setExtraLeaderSoldiers
	@tfield setExtraHeirSoldiers setExtraHeirSoldiers
	@tfield toggleUnitsBMapHighlight toggleUnitsBMapHighlight
	@tfield getBattleCamCoords getBattleCamCoords
	@tfield setReligionsLimit setReligionsLimit
	@tfield setEquipmentCosts setEquipmentCosts
	@tfield isTileFree isTileFree
	@tfield getStratHoveredCoords getStratHoveredCoords
	@tfield getBattleHoveredCoords getBattleHoveredCoords
	@tfield getTileVisibility getTileVisibility
	@tfield setGuildCooldown setGuildCooldown
	@tfield setEDUUnitsSize setEDUUnitsSize
	@tfield setBuildingChainLimit setBuildingChainLimit
	@tfield getReligionName getReligionName
	@tfield getReligionCount getReligionCount
	@tfield getCultureName getCultureName
	@tfield getClimateName getClimateName
	@tfield getSettlementInfoScroll getSettlementInfoScroll
	@tfield getReligion getReligion
	@tfield getClimateID getClimateID
	@tfield getCultureID getCultureID
	@tfield condition condition
	@tfield getOptions1 getOptions1
	@tfield getOptions2 getOptions2
	@tfield getTileMoveCost getTileMoveCost
	@tfield getCampaignDifficulty1 getCampaignDifficulty1
	@tfield getCampaignDifficulty2 getCampaignDifficulty2
	@tfield setConversionLvlFromCastle setConversionLvlFromCastle
	@tfield setConversionLvlFromCity setConversionLvlFromCity
	@tfield loadGame loadGame
	@tfield logGame logGame
	@tfield getCampaignDb getCampaignDb
	@tfield getCampaignDbExtra getCampaignDbExtra
	@tfield addModelToGame addModelToGame
	@tfield setModel setModel
	@tfield callConsole callConsole
	@tfield setScriptCounter setScriptCounter
	@tfield getScriptCounter getScriptCounter
	@tfield scriptCommand scriptCommand
	@tfield getEopAiConfig getEopAiConfig
	@tfield getRebelFaction getRebelFaction
	@tfield addBanner addBanner
	@tfield getFactionRecord getFactionRecord
	@tfield getFactionRecordNum getFactionRecordNum
	@tfield hideUnknownUnitTooltips hideUnknownUnitTooltips
	@tfield changeGeneralPosition changeGeneralPosition
	@tfield handleUnitCards handleUnitCards
	@tfield setWeaponBonusModifier setWeaponBonusModifier
	@tfield setArmourUpgradeModifier setArmourUpgradeModifier
	@tfield setPhalanxMissileDefense setPhalanxMissileDefense
	@tfield setSchiltromMissileDefense setSchiltromMissileDefense
	@tfield setShieldWallMissileDefense setShieldWallMissileDefense
	@tfield setElephantJavBonus setElephantJavBonus
	@tfield setElephantHitpointDamage setElephantHitpointDamage
	@tfield setApIsShieldPiercing setApIsShieldPiercing
	@tfield setWatchTowerRange setWatchTowerRange
	@tfield drawUnitCardOutline drawUnitCardOutline
	@tfield noMovementResetOnFlee noMovementResetOnFlee
	@tfield alwaysAbortLua alwaysAbortLua
	@tfield displayEnemyStats displayEnemyStats
	@tfield enableFamilyEventsWithoutTree enableFamilyEventsWithoutTree
	@tfield useEopFrontiers useEopFrontiers
	@tfield modelExists modelExists
	@tfield enableAiBattles enableAiBattles
	@tfield aiBattleFrequency aiBattleFrequency
	@tfield ignoreOwnershipRecruitment ignoreOwnershipRecruitment
	@tfield noAiMissileLooseFormation noAiMissileLooseFormation
	@tfield setKhakiTextColor setKhakiTextColor
	@tfield getMinorSettlementBalance getMinorSettlementBalance
	@tfield generateSprite generateSprite
	@tfield setTextureCacheSize setTextureCacheSize
	@tfield unlockWeaponLimit unlockWeaponLimit
	@tfield enableRangedWeaponUpg enableRangedWeaponUpg
	@tfield getGroundTypeMoveCost getGroundTypeMoveCost
	@tfield setGroundTypeMoveCost setGroundTypeMoveCost
	@tfield openGateOnStratMap openGateOnStratMap
	@tfield playGameSound playGameSound
	@tfield resetTooltipText resetTooltipText
	@tfield getTooltipActive getTooltipActive
	@tfield getLastCursorState getLastCursorState
	@tfield setAdvancedSettlementInfoScrollFrameSize setAdvancedSettlementInfoScrollFrameSize
	@tfield setMercsScrollNumOfLines setMercsScrollNumOfLines
	@tfield setMercsScrollParameters setMercsScrollParameters 
	@tfield setEnemyArmyUnitsScrollParameters setEnemyArmyUnitsScrollParameters 
	@tfield setRgbaTextColor setRgbaTextColor 
	@tfield enableDebugInfo enableDebugInfo 
	@tfield enableEopCamera enableEopCamera 
	@tfield viewTacticalMap viewTacticalMap 
	@tfield randomizeHealing randomizeHealing 
	@table M2TWEOP
	*/
	
	tables.M2TWEOP = luaState.create_table("M2TWEOP");


	/***
	Function to return the path to the mod folder, starts from the drive not the game folder.
	@function M2TWEOP.getModPath
	@treturn string mod path
	@usage
	mPath=M2TWEOP.getModPath();
	print(mPath);
	*/
	tables.M2TWEOP.set_function("getModPath", &gameHelpers::getModPath);
	
	/***
	Get the name of the mod folder.
	@function M2TWEOP.getModFolderName
	@treturn string mod path
	@usage
	mPath=M2TWEOP.getModFolderName();
	print(mPath);
	*/
	tables.M2TWEOP.set_function("getModFolderName", &gameHelpers::getModFolderName);
	
	/***
	Open/close the lua console.
	@function M2TWEOP.toggleConsole
	@usage
	    M2TWEOP.toggleConsole();
	*/
	tables.M2TWEOP.set_function("toggleConsole", &console::toggleConsole);
	
	/***
	Toggle developer mode.
	@function M2TWEOP.toggleDeveloperMode
	@usage
	    M2TWEOP.toggleDeveloperMode();
	*/
	tables.M2TWEOP.set_function("toggleDeveloperMode", &developerMode::toggleDeveloperMode);
	
	/***
	Reload the lua script (without restarting the plugin itself, onPluginLoad doesn't fire).
	@function M2TWEOP.reloadScript
	@usage
	    M2TWEOP.reloadScript();
	*/
	tables.M2TWEOP.set_function("reloadScript", &reloadScript);
	
	/***
	Restart the lua plugin (onPluginLoad fires).
	@function M2TWEOP.restartLua
	@usage
	    M2TWEOP.restartLua();
	*/
	tables.M2TWEOP.set_function("restartLua", &restartLua);
	
	/***
	Save the game.
	@function M2TWEOP.saveGame
	@tparam string path (start from mods)
	@usage
	M2TWEOP.saveGame("mods/bare_geomod/saves/newsave.sav");
	*/
	tables.M2TWEOP.set_function("saveGame", &gameHelpers::saveGame);
	
	/***
	Get an ancillary by name.
	@function M2TWEOP.getAncillary
	@tparam string name
	@treturn ancillary anc
	@usage
	    local anc = M2TWEOP.getAncillary("ancillary_name");
	*/
	tables.M2TWEOP.set_function("getAncillary", &characterRecordHelpers::findAncillary);
	
	/***
	Get an ancillary by index.
	@function M2TWEOP.getAncillaryByIndex
	@tparam int index
	@treturn ancillary anc
	@usage
	    local anc = M2TWEOP.getAncillaryByIndex(0);
	*/
	tables.M2TWEOP.set_function("getAncillaryByIndex", &characterRecordHelpers::getAncillaryByIndex);
	
	/***
	Get ancillary count.
	@function M2TWEOP.getAncillaryCount
	@treturn int ancNum
	@usage
		local ancNum = M2TWEOP.getAncillaryCount();
	    for i = 0, ancNum - 1 do
	        local anc = M2TWEOP.getAncillary(i)
	    end
	*/
	tables.M2TWEOP.set_function("getAncillaryCount", &characterRecordHelpers::getAncillaryCount);
	
	/***
	Get a trait by name.
	@function M2TWEOP.getTrait
	@tparam string name
	@treturn traitEntry trait
	@usage
	    local trait = M2TWEOP.getTrait("trait_name");
	*/
	tables.M2TWEOP.set_function("getTrait", &characterRecordHelpers::findTrait);

	/***
	Get a trait by index.
	@function M2TWEOP.getTraitByIndex
	@tparam int index
	@treturn traitEntry trait
	@usage
	    local trait = M2TWEOP.getTraitByIndex(0)
	 */
	tables.M2TWEOP.set_function("getTraitByIndex", &characterRecordHelpers::getTraitByIndex);
	
	/***
	Get trait count.
	@function M2TWEOP.getTraitCount
	@treturn int traitNum
	@usage
		local traitNum = M2TWEOP.getTraitCount();
		for i = 0, traitNum - 1 do
			local trait = M2TWEOP.getTraitByIndex(i)
		end
	*/
	tables.M2TWEOP.set_function("getTraitCount", &characterRecordHelpers::getTraitCount);
	
	/***
	Copy a file.
	@function M2TWEOP.copyFile
	@tparam string from
	@tparam string to
	@usage
	    M2TWEOP.copyFile(M2TWEOP.getModPath().."/saves/newsave.sav",  M2TWEOP.getModPath().."/isSaveBackupEnabled/newsave.sav");
	*/
	tables.M2TWEOP.set_function("copyFile", &gameHelpers::copyFileLua);
	
	/***
	Set a string in the expanded string table.
	@function M2TWEOP.setExpandedString
	@tparam string key
	@tparam string value
	@usage
	    M2TWEOP.setExpandedString("EMT_TURKS_FACTION_LEADER", "High King");
	*/
	tables.M2TWEOP.set_function("setExpandedString", &gameHelpers::setExpandedString);
	
	/***
	Get a string from the expanded string table.
	@function M2TWEOP.getExpandedString
	@tparam string key
	@treturn string value
	@usage
	    local value = M2TWEOP.getExpandedString("EMT_TURKS_FACTION_LEADER");
	*/
	tables.M2TWEOP.set_function("getExpandedString", &gameHelpers::getExpandedString);
	
	/***
	Set a string in the strat string table.
	@function M2TWEOP.setStratString
	@tparam string key
	@tparam string value
	@usage
		M2TWEOP.setStratString("SMT_GAMES_FREQUENCY_YEARLY", "Yearly Sacrifices");
	*/
	tables.M2TWEOP.set_function("setStratString", &gameHelpers::setStratString);
	
	/***
	Get a string from the strat string table.
	@function M2TWEOP.getStratString
	@tparam string key
	@treturn string value
	@usage
		local value = M2TWEOP.getStratString("SMT_GAMES_FREQUENCY_YEARLY");
	*/
	tables.M2TWEOP.set_function("getStratString", &gameHelpers::getStratString);
	
	/***
	Function to get the game version.
	@function M2TWEOP.getGameVersion
	@treturn int gamever (1 = disk 2 = steam)
	@usage
	M2TWEOP.getGameVersion();
	*/
	tables.M2TWEOP.set_function("getGameVersion", &gameHelpers::getGameVersion);

	/***
	This library's version name, e.g. "M2TWEOP-4.0.0".
	@tfield string eopVersion
	*/
	tables.M2TWEOP.set("eopVersion", std::string(eopConstData::eopVersionName));

	/***
	The bill/M2TWEOP-library fork's fix level: nil on any other build. Each level includes the ones
	below it. 1: ImGui text as "%s" (#2), tile.isLandConnection/isSeaCrossing (#3),
	getBuildingInQueue 1-based (#4), splitArmy nil on no split (#5), gameSTDUI.getOpenUiElements (#6).
	2: uiElementStruct:getSubElement and elementName check every pointer before reading it (a stale
	child is nil, a stale name ""), so a window's parts can be walked at any depth.
	3: gameSTDUI.getOpenUiElements also lists open message scrolls (offers, event messages), which hang
	from their message icon, not from strat_ui.
	4: gameSTDUI.getRootUiElements lists the root elements (no parent), the minimized-message icons among
	them, each pointer checked before it is read.
	5: uiElementStruct:readBytes(offset, count), an element's bytes as hex, reading only memory that can
	be read (to tell a live message icon from a cleared one, which look alike).
	6: uiElementStruct:activate(), the element's own virtual use function (slot 60), so a minimized message
	icon opens its message; execute() only suits buttons.
	7: M2TWEOP.callConsole gives the game an 8192-byte output buffer (was 100, overrun by any command
	printing more than a line or two, e.g. diplomacy_costs), and returns the whole output.
	8: M2TWEOP.proposeDeal(diplomat, receiverCharacter, receiverSettlement, offer, demand), a diplomatic
	proposal answered by the receiving AI faction's own negotiator (Steam only).
	A script that relies on one of these checks the level instead of guessing from the API's shape.
	@tfield int forkLevel
	*/
	tables.M2TWEOP.set("forkLevel", 8);

	/***
	Set perfect spy.
	@function M2TWEOP.setPerfectSpy
	@tparam bool set
	@usage
		M2TWEOP.setPerfectSpy(true);
	*/
	tables.M2TWEOP.set_function("setPerfectSpy", &campaignHelpers::setPerfectSpy);
	
	/***
	Get local faction ID.
	@function M2TWEOP.getLocalFactionID
	@treturn int localFaction
	@usage
		local localFaction = M2TWEOP.getLocalFactionID();
	*/
	tables.M2TWEOP.set_function("getLocalFactionID", &campaignHelpers::getLocalFactionID);
	
	/***
	Function to return the path to the plugin (location of your LUA files).
	@function M2TWEOP.getPluginPath
	@treturn string plugin path
	@usage
	plPath=M2TWEOP.getPluginPath();
	print(plPath);
	*/
	tables.M2TWEOP.set_function("getPluginPath", &gameHelpers::getLuaPath);
	
	/***
	Log something to the game log.
	@function M2TWEOP.logGame
	@tparam string message
	@usage
	 M2TWEOP.logGame("log message");
	*/
	tables.M2TWEOP.set_function("logGame", &gameHelpers::logStringLua);
	
	/***
	Load a savegame.
	@function M2TWEOP.loadGame
	@tparam string path starting from mods
	@usage
	 M2TWEOP.loadGame("mods/bare_geomod/saves/test.sav");
	*/
	tables.M2TWEOP.set_function("loadGame", &gameHelpers::loadSaveGame);

	/***
	Load d3d texture
	@function M2TWEOP.loadTexture
	@tparam string path full path to texture
	@treturn int x size of the image
	@treturn int y size of the image
	@treturn int id of the image
	@usage
	-- This function supports the following file formats: .bmp, .dds, .dib, .hdr, .jpg, .pfm, .png, .ppm, and .tga.
	-- Recommended to use .dds for best performance
	-- Note: Doing image scaling and format conversion at load time can be slow. Store images in the format and resolution they will be used.
	-- More info: https://learn.microsoft.com/en-us/windows/win32/direct3d9/d3dxcreatetexturefromfileex
	local testImage = { x = 0, y = 0, img = nil};
	testImage.x, testImage.y, testImage.img=M2TWEOP.loadTexture(M2TWEOP.getModPath().."/youneuoy_textures/test.dds");
	*/

	tables.M2TWEOP.set_function("loadTexture", &graphicsExport::loadTextureToGame);
	
	/***
	Unload d3d texture
	@function M2TWEOP.unloadTexture
	@tparam int id of the image
	@usage
	local testImage = { x = 0, y = 0, img = nil};
	testImage.x, testImage.y, testImage.img=M2TWEOP.loadTexture(M2TWEOP.getModPath().."/youneuoy_textures/test.dds");
	M2TWEOP.unloadTexture(testImage.img);
	*/
	tables.M2TWEOP.set_function("unloadTexture", &graphicsExport::unloadTextureFromGame);
	
	/***
	Sets the limit of ancillaries per character on the stratmap.
	@function M2TWEOP.setAncillariesLimit
	@tparam int newLimit default: 8, maximum: 127
	@usage
	M2TWEOP.setAncillariesLimit(15);
	*/
	tables.M2TWEOP.set_function("setAncillariesLimit", &gameHelpers::setAncLimit);

	/***
	Unlocks all console commands, also allows the use of the 'control' command to change factions in singleplayer campaigns.
	@function M2TWEOP.unlockGameConsoleCommands
	@usage
	M2TWEOP.unlockGameConsoleCommands();
	*/
	tables.M2TWEOP.set_function("unlockGameConsoleCommands", &gameHelpers::unlockConsoleCommands);
	
	/***
	Sets the maximum amount of soldiers a general's bodyguard unit can replenish to. The value is multiplied by the unit size modifiers (e.g Huge = 2.5 multiplier)
	@function M2TWEOP.setMaxBgSize
	@tparam int newSize Default: 31
	@usage
	M2TWEOP.setMaxBgSize(100) -- On huge unit size, 100*2.5 = 250 max bodyguard size
	M2TWEOP.setMaxBgSize(150) -- On huge unit size, 150*2.5 = 300 max bodyguard size
	M2TWEOP.setMaxBgSize(50)  -- On huge unit size, 50*2.5 = 125 max bodyguard size
	*/
	tables.M2TWEOP.set_function("setMaxBgSize", &gameHelpers::setMaxBgSize);
	
	/***
	Sets the minimum amount of soldiers a general's bodyguard unit can replenish to. The value is multiplied by the unit size modifiers (e.g Huge = 2.5 multiplier)
	@function M2TWEOP.setMinBgSize
	@tparam int newSize Default: 4
	@usage
	M2TWEOP.setMaxBgSize(1)
	*/
	tables.M2TWEOP.set_function("setMinBgSize", &gameHelpers::setMinBgSize);
	
	/***
	Sets the extra amount of soldiers faction leaders get. The value is multiplied by the unit size modifiers (e.g Huge = 2.5 multiplier)
	@function M2TWEOP.setExtraLeaderSoldiers
	@tparam int newSize Default: 6
	@usage
	M2TWEOP.setExtraLeaderSoldiers(8)
	*/
	tables.M2TWEOP.set_function("setExtraLeaderSoldiers", &m2tweopOptions::setExtraLeaderSoldiers);
	
	/***
	Sets the extra amount of soldiers faction heirs get. The value is multiplied by the unit size modifiers (e.g Huge = 2.5 multiplier)
	@function M2TWEOP.setExtraHeirSoldiers
	@tparam int newSize Default: 4
	@usage
	M2TWEOP.setExtraHeirSoldiers(6)
	*/
	tables.M2TWEOP.set_function("setExtraHeirSoldiers", &m2tweopOptions::setExtraHeirSoldiers);

	/***
	Sets the new maximum soldier count.
	@function M2TWEOP.setEDUUnitsSize
	@tparam int minSize maximum: 300
	@tparam int maxSize maximum: 300
	@usage
	M2TWEOP.setEDUUnitsSize(1,300);
	*/
	tables.M2TWEOP.set_function("setEDUUnitsSize", &gameHelpers::setMaxUnitSize);

	/***
	Set a size limit for UI texture cache. The new maximum size is 2048 x 2048. This also changes the maximum size for map_regions.tga. Don't use regions that are too gigantic!   
	@function M2TWEOP.setTextureCacheSize
	@usage
	M2TWEOP.setTextureCacheSize();
	*/
	tables.M2TWEOP.set_function("setTextureCacheSize", &gameHelpers::setTextureCacheSize);

	/***
	Set the weapon limit for units to 3.
	@function M2TWEOP.unlockWeaponLimit
	@usage
	M2TWEOP.unlockWeaponLimit();
	*/
	tables.M2TWEOP.set_function("unlockWeaponLimit", &gameHelpers::unlockWeaponLimit);

	/***
	Opens or closes settlement and fort gates for the current siege on both the strategic and tactical maps, regardless of the presence of spies. The "Assault" button will be active.   
	@function M2TWEOP.openGateOnStratMap
	@tparam bool set
	@usage
	function onStartSiege(x,y)
		M2TWEOP.openGateOnStratMap(true);
	end
	*/
	tables.M2TWEOP.set_function("openGateOnStratMap", &m2tweopOptions::openGateOnStratMap);

	/***
	Enables the specified game sound event (see SOUND_EVENTS in soundEvents.lua).   
	@function M2TWEOP.playGameSound
	@tparam int sound event
	@usage
	M2TWEOP.playGameSound(196);

	require('soundEvents')
	M2TWEOP.playGameSound(SOUND_EVENTS.STRAT_DESTROY_BUILDING);
	*/
	tables.M2TWEOP.set_function("playGameSound", &gameHelpers::playGameSound);

	/***
	Reset current game tooltip text.   
	@function M2TWEOP.resetTooltipText
	@tparam string text
	@usage
	M2TWEOP.resetTooltipText("new text");
	*/
	tables.M2TWEOP.set_function("resetTooltipText", &gameHelpers::resetTooltipText);

	/***
	Get game tooltip activity.   
	@function M2TWEOP.getTooltipActive
	@treturn bool isActive true = active, false = not active
	@usage
	isActive = M2TWEOP.getTooltipActive();
	*/
	tables.M2TWEOP.set_function("getTooltipActive", &gameHelpers::getTooltipActive);

	/***
	Get game last cursor state.   
	@function M2TWEOP.getLastCursorState
	@treturn int cursorState use enum: cursorState
	@usage
	DISABLE_TOOLTIP = true;
	function onCreateTooltip(text)
		local lastCursorState = M2TWEOP.getLastCursorState();
		local xCoord, yCoord = M2TWEOP.getGameTileCoordsWithCursor();
		if lastCursorState==cursorState.onStratMap and((xCoord==400 and yCoord==52) or(xCoord==398 and yCoord==53)) then
			return "onCreateTooltip: newText";
		elseif lastCursorState==cursorState.onMinMap and DISABLE_TOOLTIP then
			return "disable"; -- disable tooltip on min map
		end
	end
	*/
	tables.M2TWEOP.set_function("getLastCursorState", &gameHelpers::getLastCursorState);

	/***
	Change the frame size in the "advanced_settlement_info_scroll" scroll. By default: 442 x 358.   
	@function M2TWEOP.setAdvancedSettlementInfoScrollFrameSize
	@tparam int height
	@tparam int width
	@usage
	function onCampaignMapLoaded()
		M2TWEOP.setAdvancedSettlementInfoScrollFrameSize(442, 479);
	end
	*/
	tables.M2TWEOP.set_function("setAdvancedSettlementInfoScrollFrameSize", &gameHelpers::setAdvancedSettlementInfoScrollFrameSize);

	/***
	//Set the number of lines in the mercenaries menu. By default: 3.   
	@function M2TWEOP.setMercsScrollNumOfLines
	@tparam int numOfLines 1-3
	@usage
	function onPluginLoad()
		M2TWEOP.setMercsScrollNumOfLines(1);
	end
	*/
	tables.M2TWEOP.set_function("setMercsScrollNumOfLines", &gameHelpers::setMercsScrollNumOfLines);

	/***
	Set parameters for the mercenary scroll. By default: 18, 6, 9, 3, 92.   
	@function M2TWEOP.setMercsScrollParameters
	@tparam int maxSlotsLeft on the left
	@tparam int maxSlotsInLineLeft on the left
	@tparam int maxSlotsRight on the right
	@tparam int maxSlotsInLineRight on the right
	@tparam int traitsListHeight
	@usage
	function onPluginLoad()
		M2TWEOP.setMercsScrollParameters(14, 7, 4, 2, 142);
	end
	*/
	tables.M2TWEOP.set_function("setMercsScrollParameters", &gameHelpers::setMercsScrollParameters);

	/***
	Set parameters for the enemy army units scroll. By default: 18, 9, 42, 56.   
	@function M2TWEOP.setEnemyArmyUnitsScrollParameters
	@tparam int maxSlots
	@tparam int maxSlotsInLine
	@tparam int iconWidth
	@tparam int iconHeight
	@usage
	function onPluginLoad()
		M2TWEOP.setEnemyArmyUnitsScrollParameters(20, 10, 39, 55); 
	end
	*/
	tables.M2TWEOP.set_function("setEnemyArmyUnitsScrollParameters", &gameHelpers::setEnemyArmyUnitsScrollParameters);

	/***
	Gets a struct containing color information about the settlement info scroll.
	@function M2TWEOP.getSettlementInfoScroll
	@treturn settlementInfoScroll infoScroll
	@usage
	// Make the words "Income" on the Settlement Info scroll red
	settlementInfoScroll = M2TWEOP.getSettlementInfoScroll();
	settlementInfoScroll:getUIStrings.incomeString.red = 255
	settlementInfoScroll:getUIStrings.incomeString.green = 0
	settlementInfoScroll:getUIStrings.incomeString.blue = 0
	*/
	tables.M2TWEOP.set_function("getSettlementInfoScroll", &gameUiHelpers::getSettlementInfoScroll);

	/***
	* Sets the new maximum amount of building levels within a chain.
	* @function M2TWEOP.setBuildingChainLimit
	* @tparam int limit default: 9, maximum: 56
	* @usage
	* M2TWEOP.setBuildingChainLimit(12);
	*/
	tables.M2TWEOP.set_function("setBuildingChainLimit", &gameHelpers::setBuildingChainLimit);

	/***
	* Sets which level of castle converts to which level of city.
	* @function M2TWEOP.setConversionLvlFromCastle
	* @tparam int castleLvl 0-5
	* @tparam int convertToLvl 0-6, 6 means conversion from that level is disabled
	* @usage
	* M2TWEOP.setConversionLvlFromCastle(3,3)
	*/
	tables.M2TWEOP.set_function("setConversionLvlFromCastle", &settlementConversionLvlSetter::setConversionLvlFromCastle);

	/***
	* Sets which level of city converts to which level of castle.
	* @function M2TWEOP.setConversionLvlFromCity
	* @tparam int cityLvl 0-5
	* @tparam int convertToLvl 0-6, 6 means conversion from that level is disabled
	* @usage
	* M2TWEOP.setConversionLvlFromCity(3,3)
	*/
	tables.M2TWEOP.set_function("setConversionLvlFromCity", &settlementConversionLvlSetter::setConversionLvlFromCity);

	/***
	* Sets the minimum number of turns until the next guild offer after a rejection by the player.
	* @function M2TWEOP.setGuildCooldown
	* @tparam int turns default: 10
	* @usage
	* M2TWEOP.setGuildCooldown(5)
	*/
	tables.M2TWEOP.set_function("setGuildCooldown", &gameHelpers::setGuildCooldown);
	
	/***
	Toggle the highlighting of units on the tactical map.
	@function M2TWEOP.toggleUnitsBMapHighlight
	@usage
	M2TWEOP.toggleUnitsBMapHighlight();
	*/
	tables.M2TWEOP.set_function("toggleUnitsBMapHighlight", &gameHelpers::toggleUnitHighlight);

	/***
	Get the current x, y and z coords of the battlemap camera
	@function M2TWEOP.getBattleCamCoords
	@treturn battleCameraStruct Camera struct
	@usage
	local cameraCoords = M2TWEOP.getBattleCamCoords();
	-- Zoom out the camera beyond it's normal range
	cameraCoords.zCoord = 500;
	*/
	tables.M2TWEOP.set_function("getBattleCamCoords", &battleHelpers::getBattleCamCoords);

	/***
	Set the maximum number of religions in the mod (per descr\_religions.txt). Do not use religions > 10 in CombatVsReligion attributes!
	@function M2TWEOP.setReligionsLimit
	@tparam int newLimit maximum: 127
	@usage
	M2TWEOP.setReligionsLimit(25);
	*/
	tables.M2TWEOP.set_function("setReligionsLimit", &gameHelpers::setReligionsLimit);

	/***
	Set the siege points required to make different siege equipment.
	@function M2TWEOP.setEquipmentCosts
	@tparam int equipmentType 0 = ram, 1 = ladder, 2 = siege tower
	@tparam int newCost
	@usage
		M2TWEOP.setEquipmentCosts(0, 25);
	*/
	tables.M2TWEOP.set_function("setEquipmentCosts", &gameHelpers::setEquipmentCosts);

	/***
	Checks if a tile is free.
	@function M2TWEOP.isTileFree
	@tparam int X coordinate of the tile.
	@tparam int Y coordinate of the tile.
	@return boolean isFree
	@usage
		M2TWEOP.isTileFree(55,25);
	*/
	tables.M2TWEOP.set_function("isTileFree", &stratMapHelpers::isTileFreeLua);
	
	/***
	Get the hovered tile coordinates on the strategy map.
	@function M2TWEOP.getStratHoveredCoords
	@treturn int x
	@treturn int y
	@usage
		local x,y=M2TWEOP.getStratHoveredCoords();
	*/
	tables.M2TWEOP.set_function("getStratHoveredCoords", &stratMapHelpers::getStratHoveredCoords);
	
	
	/***
	Get the hovered position coordinates on the battle map.
	@function M2TWEOP.getBattleHoveredCoords
	@treturn float x
	@treturn float y
	@treturn float z
	@usage
		local x,y,z = M2TWEOP.getBattleHoveredCoords();
	*/
	tables.M2TWEOP.set_function("getBattleHoveredCoords", &stratMapHelpers::getBattleHoveredCoords);
	tables.M2TWEOP.set_function("getGameTileCoordsWithCursor", &stratMapHelpers::getStratHoveredCoords);
	tables.M2TWEOP.set_function("getTileRegionID", &stratMapHelpers::getTileRegionID);
	
	/***
	Get a specific tile's visibility according to faction (i.e can a faction see a tile) Note: Once the tile has been seen by a faction, it will always return true. e.g If you have spotted a settlement but it is now outside of the fog of war, it will still be classed as visible. 
	@function M2TWEOP.getTileVisibility
	@tparam factionStruct faction Faction to check
	@tparam int xCoord x coord of the tile
	@tparam int yCoord y coord of the tile
	@treturn bool isVisible true = visible, false = not visible
	@usage
	local faction = CAMPAIGN:getFaction("england")
	local isVisible = M2TWEOP.getTileVisibility(faction, xCoord, yCoord)
	if isVisible == true then 
		print("Tile is visible to faction "..faction.name)
	else
		print("Tile is not visible to faction "..faction.name)
	end
	*/
	tables.M2TWEOP.set_function("getTileVisibility", &factionHelpers::getTileVisibility);
	tables.M2TWEOP.set_function("getRegionOwner", &stratMapHelpers::getRegionOwner);
	
	/***
	Get religion name by index.
	@function M2TWEOP.getReligionName
	@tparam int index
	@treturn string name
	@usage
	local religionName = M2TWEOP.getReligionName(1);
	*/
	tables.M2TWEOP.set_function("getReligionName", &gameHelpers::getReligionName);
	
	/***
	Get the amount of religions.
	@function M2TWEOP.getReligionCount
	@treturn int religionCount
	@usage
	local religionCount = M2TWEOP.getReligionCount();
	*/
	tables.M2TWEOP.set_function("getReligionCount", &gameHelpers::getReligionCount);
	
	/***
	Get culture name by index.
	@function M2TWEOP.getCultureName
	@tparam int index
	@treturn string name
	@usage
	local name = M2TWEOP.getCultureName(1);
	*/
	tables.M2TWEOP.set_function("getCultureName", &gameHelpers::getCultureName);
	
	/***
	Get climate name by index.
	@function M2TWEOP.getClimateName
	@tparam int index
	@treturn string name
	@usage
	local name = M2TWEOP.getClimateName(1);
	*/
	tables.M2TWEOP.set_function("getClimateName", &gameHelpers::getClimateName);
	
	/***
	Get religion ID by name.
	@function M2TWEOP.getReligion
	@tparam string name
	@treturn int index
	@usage
	local religion = M2TWEOP.getReligion("catholic");
	*/
	tables.M2TWEOP.set_function("getReligion", &gameHelpers::getReligionN);
	
	/***
	Get culture ID by name.
	@function M2TWEOP.getCultureID
	@tparam string name
	@treturn int index
	@usage
	local cultureID = M2TWEOP.getCultureID("southern_european");
	*/
	tables.M2TWEOP.set_function("getCultureID", &gameHelpers::getCultureN);
	
	/***
	Get climate ID by name.
	@function M2TWEOP.getClimateID
	@tparam string name
	@treturn int index
	@usage
	local climateID = M2TWEOP.getClimateID("sandy_desert");
	*/
	tables.M2TWEOP.set_function("getClimateID", &gameHelpers::getClimateN);
	
	/***
	Get some game options.
	@function M2TWEOP.getOptions1
	@treturn options1 options
	@usage
	local options = M2TWEOP.getOptions1();
	*/
	tables.M2TWEOP.set_function("getOptions1", &gameHelpers::getOptions1);
	
	/***
	Get some game options.
	@function M2TWEOP.getOptions2
	@treturn options2 options
	@usage
		local options = M2TWEOP.getOptions2();
	*/
	tables.M2TWEOP.set_function("getOptions2", &gameHelpers::getOptions2);
	
	/***
	Get the campaign difficulty modifiers. Note: If making changes, make sure to re-apply in onPreFactionTurnStart
	@function M2TWEOP.getCampaignDifficulty1
	@treturn campaignDifficulty1 options
	@usage
	function onPreFactionTurnStart(eventData)
		local difficultyOptions1 = M2TWEOP.getCampaignDifficulty1();
		difficultyOptions1.orderFromGrowth = 0
	end
	*/
	tables.M2TWEOP.set_function("getCampaignDifficulty1", &campaignHelpers::getCampaignDifficulty1);
	
	/***
	Get the campaign difficulty modifiers. Note: If making changes, make sure to re-apply in onPreFactionTurnStart
	@function M2TWEOP.getCampaignDifficulty2
	@treturn campaignDifficulty2 options
	@usage
	function onPreFactionTurnStart(eventData)
		local difficultyOptions2 = M2TWEOP.getCampaignDifficulty2();
		difficultyOptions2.popGrowthBonusAi = 0
	end
	*/
	tables.M2TWEOP.set_function("getCampaignDifficulty2", &campaignHelpers::getCampaignDifficulty2);
	
	/***
	Get the campaign options.
	@function M2TWEOP.getCampaignDb
	@treturn campaignDb options
	@usage
		local options = M2TWEOP.getCampaignDb();
	*/
	tables.M2TWEOP.set_function("getCampaignDb", &campaignHelpers::getCampaignDb);
	
	/***
	Get the campaign options.
	@function M2TWEOP.getCampaignDbExtra
	@treturn campaignDbExtra options
	@usage
		local options = M2TWEOP.getCampaignDbExtra();
	*/
	tables.M2TWEOP.set_function("getCampaignDbExtra", &campaignHelpers::getCampaignDbExtra);
	
	/***
	Add a new .cas campaign strategy model to the game with a unique ID. This should be called during onPluginLoad()
	@function M2TWEOP.addModelToGame
	@tparam string path Relative path from the modfolder (starting with "data/").
	@tparam int modelId  Unique ID to use the model later.
	@tparam bool isSettlement optional
	@usage
		M2TWEOP.addModelToGame("data/models_strat/residences/invisible.CAS",1);
	*/
	tables.M2TWEOP.set_function("addModelToGame", sol::overload(
				sol::resolve<void(const std::string&, uint32_t)>(stratModelsChange::addModelToGameNoBool),
				sol::resolve<void(const std::string&, uint32_t, bool)>(stratModelsChange::addModelToGame)
			));
	
	/***
	Check game condition.
	@function M2TWEOP.condition
	@tparam string condition
	@tparam eventTrigger|nil eventData
	@treturn bool isTrue
	@usage
		if M2TWEOP.condition("InEnemyLands", eventData) then
			--do stuff
		end
	*/
	tables.M2TWEOP.set_function("condition", &gameHelpers::conditionLua);
	
	/***
	Calculate movement point cost between two adjacent tiles.
	@function M2TWEOP.getTileMoveCost
	@tparam int originX
	@tparam int originY
	@tparam int targetX only adjacent tiles! Does not calculate paths just the cost of moving from one tile to another.
	@tparam int targetY only adjacent tiles! Does not calculate paths just the cost of moving from one tile to another.
	@treturn float moveCost
	@usage
		local moveCost = M2TWEOP.getTileMoveCost(153, 245, 154, 245);
	*/
	tables.M2TWEOP.set_function("getTileMoveCost", &stratMapHelpers::getTileMoveCost);
	
	/***
	Set the strategy model for object at specified coordinates, works only for supported object types
	@function M2TWEOP.setModel
	@tparam int xCoord
	@tparam int yCoord
	@tparam int modelId used for: watchtower, resource, settlement, fort, port
	@tparam int modelId2 used for: fort wall (use fort coords), dock (use port coords)
	@usage
		M2TWEOP.addModelToGame("data/models_strat/residences/invisible.CAS",1)
		M2TWEOP.setModel(288,257,1,1)
	*/
	tables.M2TWEOP.set_function("setModel", sol::overload(&stratModelsChange::setModel,&stratModelsChange::setModelOneVar));

	/***
	Execute a Medieval II console command.
	@function M2TWEOP.callConsole
	@tparam string command
	@tparam string args
	@treturn string error Note: string can be empty but not nil
	@usage
	-- Creating units, adding money
		function onCharacterSelected(eventData)
			local selectedChar = eventData.character
			local err = M2TWEOP.callConsole("add_money", "2321")
			local err2 = M2TWEOP.callConsole("create_unit", "testcharacter 'Cool Unit' 4 1 1 1")
			print(err)
			print(err2)
		end
	*/
	tables.M2TWEOP.set_function("callConsole", &gameHelpers::callConsole);

	/***
	Propose a deal the way the diplomacy scroll does, and get the receiving AI faction's own answer. The proposal is judged by the same negotiator the game uses for a player's proposal, and an accepted deal is carried out by the game. Steam 1.5 only. Call it once per tick, never from inside an event it raises. The game's own reply scroll may open for a human sender.
	Item keys, in offer (what the sender gives) or demand (what it asks): money, tribute = {amount, years}, regions = {regionID...}, attack = {factionID...}, protectorate, access, map; ceasefire, alliance and trade in either table.
	@function M2TWEOP.proposeDeal
	@tparam character diplomat The sender's character who meets the receiver.
	@tparam character receiverCharacter The receiver's character met, or nil.
	@tparam settlementStruct receiverSettlement The receiver's settlement met, or nil.
	@tparam table offer
	@tparam table demand
	@treturn table {result = "accept"|"accept_with_penalty"|"decline"|"reject"|"insult"|"counter"|"other"|"refused", code, value, reason, counter = {sender, receiver, offer, demand, ceasefire, alliance, trade}}
	@usage
	local r = M2TWEOP.proposeDeal(diplomat, nil, paris, {money = 2000, ceasefire = true}, {})
	print(r.result, r.value, r.reason)
	*/
	tables.M2TWEOP.set_function("proposeDeal", &gameHelpers::proposeDeal);
	
	/***
	Set an event\_counter value, does not work for counters, only event\_counters.
	@function M2TWEOP.setScriptCounter
	@tparam string counterName
	@tparam int value
	@usage
		M2TWEOP.setScriptCounter("SomeCounter", 25)
	*/
	tables.M2TWEOP.set_function("setScriptCounter", &gameHelpers::setScriptCounter);
	
	/***
	Get a script counter value, works for counters and for event\_counters
	@function M2TWEOP.getScriptCounter
	@tparam string counterName The name of the counter
	@treturn int counterValue Returns the value of the counter
	@usage
 	---@param eventData eventTrigger
		function onEventCounter(eventData)
    			-- get the name and value of the triggered counter
    			local counterName = eventData.eventCounter
    			local counterValue =  M2TWEOP.getScriptCounter(counterName)
    			print('counter : '..counterName..' has been set to : '..counterValue)
		end
	*/
	tables.M2TWEOP.set_function("getScriptCounter", &gameHelpers::getScriptCounterNoBool);
	
	/***
	Get AI config.
	@function M2TWEOP.getEopAiConfig
	@treturn eopAiConfig config
	@usage
		local config = M2TWEOP.getEopAiConfig()
	*/
	tables.M2TWEOP.set_function("getEopAiConfig", &globalEopAiConfig::getInstanceLua);
	
	/***
	Get a rebel faction.
	@function M2TWEOP.getRebelFaction
	@tparam string name
	@treturn eopRebelFaction rebelFac
	@usage
		local bandits = M2TWEOP.getRebelFaction("Bandits")
	*/
	tables.M2TWEOP.set_function("getRebelFaction", &eopRebelFactionDb::getRebelFactionLua);
	
	/***
	Get a faction record.
	@function M2TWEOP.getFactionRecord
	@tparam int factionID
	@treturn factionRecord facRecord
	@usage
		local facRecord = M2TWEOP.getFactionRecord(sett.creatorFactionID)
	*/
	tables.M2TWEOP.set_function("getFactionRecord", &factionHelpers::getFactionRecord);
	
	/***
	Get amount of factions in descr_sm_factions.
	@function M2TWEOP.getFactionRecordNum
	@treturn int facNum
	@usage
		local facNum = M2TWEOP.getFactionRecordNum()
	*/
	tables.M2TWEOP.set_function("getFactionRecordNum", &factionHelpers::getFactionRecordNum);
	
	/***
	Hides tooltips for unknown units, only use if you use empty card instead of question mark as the UI. Disabled by default.
	@function M2TWEOP.hideUnknownUnitTooltips
	@tparam bool set
	@usage
		M2TWEOP.hideUnknownUnitTooltips(true)
	*/
	tables.M2TWEOP.set_function("hideUnknownUnitTooltips", &m2tweopOptions::setHideUnknownUnitTooltips);
	
	/***
	Recalculates frontier tiles for the AI using EOP algorithms.
	@function M2TWEOP.useEopFrontiers
	@tparam bool set
	@usage
		M2TWEOP.useEopFrontiers(true)
	*/
	tables.M2TWEOP.set_function("useEopFrontiers", &m2tweopOptions::setUseEopFrontiers);
	
	/***
	Don't require edu ownership for recruitment. Disabled by default.
	@function M2TWEOP.ignoreOwnershipRecruitment
	@tparam bool set
	@usage
		M2TWEOP.ignoreOwnershipRecruitment(true)
	*/
	tables.M2TWEOP.set_function("ignoreOwnershipRecruitment", &m2tweopOptions::setIgnoreOwnershipRecruitment);
	
	/***
	Place the general in inside the unit instead of the left edge to make him less vulnerable to cavalry charges. Also puts last officer in that spot for units without a general due to game limitations.
	@function M2TWEOP.changeGeneralPosition
	@tparam bool set
	@usage
		M2TWEOP.changeGeneralPosition(true)
	*/
	tables.M2TWEOP.set_function("changeGeneralPosition", &m2tweopOptions::setChangeGeneralPosition);
	
	/***
	Check if a model is a valid entry in the bmdb.
	@function M2TWEOP.modelExists
	@tparam string modelName
	@treturn bool exists
	@usage
		local exists = M2TWEOP.modelExists("england_knight")
	*/
	tables.M2TWEOP.set_function("modelExists", &unitHelpers::modelExists);
	
	/***
	Set if armour piercing missile attacks also halve shield stat. Default: true
	@function M2TWEOP.setApIsShieldPiercing
	@tparam bool set Default: true
	@usage
		M2TWEOP.setApIsShieldPiercing(false)
	*/
	tables.M2TWEOP.set_function("setApIsShieldPiercing", &m2tweopOptions::setApIsShieldPiercing);
	
	/***
	Faction specific unit cards are always chosen if found. Enabled by default.
	@function M2TWEOP.handleUnitCards
	@tparam bool set
	@usage
		M2TWEOP.handleUnitCards(true)
	*/
	tables.M2TWEOP.set_function("handleUnitCards", &m2tweopOptions::setHandleUnitCards);
	
	/***
	Set attack added for each level of weapon bonus. Default: 3.
	@function M2TWEOP.setWeaponBonusModifier
	@tparam int modifier Default: 3
	@usage
		M2TWEOP.setWeaponBonusModifier(1)
	*/
	tables.M2TWEOP.set_function("setWeaponBonusModifier", &m2tweopOptions::setWeaponBonusModifier);
	
	/***
	Set armour added for each level of armour upgrade. Default: 2.
	@function M2TWEOP.setArmourUpgradeModifier
	@tparam int modifier Default: 2
	@usage
		M2TWEOP.setArmourUpgradeModifier(1)
	*/
	tables.M2TWEOP.set_function("setArmourUpgradeModifier", &m2tweopOptions::setArmourBonusModifier);
	
	/***
	Set amount of extra defense against missiles phalanx formation gives. Default: 4.
	@function M2TWEOP.setPhalanxMissileDefense
	@tparam int bonus Default: 4
	@usage
		M2TWEOP.setPhalanxMissileDefense(0)
	*/
	tables.M2TWEOP.set_function("setPhalanxMissileDefense", &m2tweopOptions::setPhalanxMissileDefense);
	
	/***
	Set amount of extra defense against missiles schiltrom formation gives. Default: 1.
	@function M2TWEOP.setSchiltromMissileDefense
	@tparam int bonus Default: 1
	@usage
		M2TWEOP.setSchiltromMissileDefense(0)
	*/
	tables.M2TWEOP.set_function("setSchiltromMissileDefense", &m2tweopOptions::setSchiltromMissileDefense);
	
	/***
	Set amount of extra defense against missiles shieldwall formation gives. Default: 0.
	@function M2TWEOP.setShieldWallMissileDefense
	@tparam int bonus Default: 0
	@usage
		M2TWEOP.setShieldWallMissileDefense(2)
	*/
	tables.M2TWEOP.set_function("setShieldWallMissileDefense", &m2tweopOptions::setShieldWallMissileDefense);
	
	/***
	Set amount of hitpoint damage javelins do to elephants. Default: 4.
	@function M2TWEOP.setElephantHitpointDamage
	@tparam int damage Default: 4
	@usage
		M2TWEOP.setElephantHitpointDamage(0)
	*/
	tables.M2TWEOP.set_function("setElephantHitpointDamage", &m2tweopOptions::setElephantHitpointDamage);
	
	/***
	Set amount of bonus attack thrown attribute gives against elephants. Default: 10.
	@function M2TWEOP.setElephantJavBonus
	@tparam int bonus Default: 10
	@usage
		M2TWEOP.setElephantJavBonus(2)
	*/
	tables.M2TWEOP.set_function("setElephantJavBonus", &m2tweopOptions::setElephantJavBonus);
	
	/***
	Enable ranged attack bonus from weapon upgrades. Enabled by default in EOP.
	@function M2TWEOP.enableRangedWeaponUpg
	@tparam bool set
	@usage
		M2TWEOP.enableRangedWeaponUpg(true)
	*/
	tables.M2TWEOP.set_function("enableRangedWeaponUpg", &m2tweopOptions::setEnableRangedWeaponUpg);
	
	/***
	Draw white outline around soldier numbers on the unit card. Enabled by default in EOP.
	@function M2TWEOP.drawUnitCardOutline 
	@tparam bool set
	@usage
		M2TWEOP.drawUnitCardOutline(true)
	*/
	tables.M2TWEOP.set_function("drawUnitCardOutline", &m2tweopOptions::setDrawUnitCardOutline);
	
	/***
	Disable movement being set to 0 after a character withdraws from battle. This favours the player, because they aren't affected due to the turn order (end of slave turn gives everyone their movement back as well). Enabled by default in EOP.
	@function M2TWEOP.noMovementResetOnFlee 
	@tparam bool set
	@usage
		M2TWEOP.noMovementResetOnFlee(true)
	*/
	tables.M2TWEOP.set_function("noMovementResetOnFlee", &m2tweopOptions::setNoMovementResetOnFlee);
	
	/***
	Disable AI units going into loose formation while being shot at. Enabled by default in EOP.
	@function M2TWEOP.noAiMissileLooseFormation 
	@tparam bool set
	@usage
		M2TWEOP.noAiMissileLooseFormation(true)
	*/
	tables.M2TWEOP.set_function("noAiMissileLooseFormation", &gameHelpers::setNoAiLoose);
	
	/***
	Always abort on LUA errors. Prevents savegame corruption.
	@function M2TWEOP.alwaysAbortLua 
	@tparam bool set
	@usage
		M2TWEOP.alwaysAbortLua(true)
	*/
	tables.M2TWEOP.set_function("alwaysAbortLua", &m2tweopOptions::setAlwaysAbortLua);
	
	/***
	Display enemy stats such as kills post battle, instead of only player. Enabled by default in EOP.
	@function M2TWEOP.displayEnemyStats 
	@tparam bool set
	@usage
		M2TWEOP.displayEnemyStats(true)
	*/
	tables.M2TWEOP.set_function("displayEnemyStats", &gameHelpers::setDisplayEnemyStats);
	
	/***
	Enable watching AI battles for AI campaigns instead of autoresolve. Disabled by default.
	@function M2TWEOP.enableAiBattles 
	@tparam bool set
	@usage
		M2TWEOP.enableAiBattles(true)
	*/
	tables.M2TWEOP.set_function("enableAiBattles", &m2tweopOptions::setEnableAiBattles);
	
	/***
	Instead of first soldiers that died, random soldiers will be healed. Enabled by default.
	@function M2TWEOP.randomizeHealing 
	@tparam bool set
	@usage
		M2TWEOP.randomizeHealing(true)
	*/
	tables.M2TWEOP.set_function("randomizeHealing", &m2tweopOptions::setRandomizeHealing);
	
	/***
	If AI battles are enabled, how often should they occur (for example 2 means every other battle). 1 by default.
	@function M2TWEOP.aiBattleFrequency 
	@tparam int frequency
	@usage
		M2TWEOP.aiBattleFrequency(2)
	*/
	tables.M2TWEOP.set_function("aiBattleFrequency", &m2tweopOptions::setAiBattleFrequency);

	/***
	Set watchtower range. Default: 10.
	@function M2TWEOP.setWatchTowerRange
	@tparam int newRange
	@usage
		M2TWEOP.setWatchTowerRange(20)
	*/
	tables.M2TWEOP.set_function("setWatchTowerRange", &m2tweopOptions::setWatchTowerRange);
	
	/***
	Factions without a family tree or a teutonic one still get marriage offers and produce children. Enabled by default.
	@function M2TWEOP.enableFamilyEventsWithoutTree
	@tparam bool set
	@usage
		M2TWEOP.enableFamilyEventsWithoutTree(true)
	*/
	tables.M2TWEOP.set_function("enableFamilyEventsWithoutTree", &m2tweopOptions::setEnableFamilyEventsForTeutonic);
	
	/***
	Change color of default khaki text.
	@function M2TWEOP.setKhakiTextColor
	@tparam int r
	@tparam int g
	@tparam int b
	@usage
		M2TWEOP.setKhakiTextColor(0,0,0)
	*/
	tables.M2TWEOP.set_function("setKhakiTextColor", &m2tweopOptions::setKhakiTextColor);
	
	/***
	Change one RGBA color to another.
	@function M2TWEOP.setRgbaTextColor
	@tparam table target rgba
	@tparam table new rgba
	@usage
	function onPluginLoad()
		--[[
			RGBA:
			black				0, 0, 0, 255
			white				255, 255, 255, 255
			khaki				128, 119, 97, 255
			grey                76, 72, 54, 255
			dark brown			75, 60, 10, 255
			gold				255, 245, 139, 255
			red			        200, 0, 0, 255
			yellow		     	255, 247, 119, 255
			blue				9, 76, 165, 255
			strat map shadows   0, 0, 0, 128
			tooltips background 0, 0, 0, 128
		--]]
		M2TWEOP.setRgbaTextColor({0, 0, 0, 255},       {0, 0, 255, 255});     -- black
		M2TWEOP.setRgbaTextColor({255, 255, 255, 255}, {0, 255, 0, 255});     -- white
		M2TWEOP.setRgbaTextColor({128, 119, 97, 255},  {202, 49, 216, 255});  -- khaki == setKhakiTextColor 1
		M2TWEOP.setRgbaTextColor({76, 72, 54, 255},    {202, 49, 216, 255});  -- grey == setKhakiTextColor 2
		M2TWEOP.setRgbaTextColor({75, 60, 10, 255},    {202, 49, 216, 255});  -- dark brown == setKhakiTextColor 3
		M2TWEOP.setRgbaTextColor({255, 245, 139, 255}, {255, 159, 34, 255});  -- gold
		M2TWEOP.setRgbaTextColor({200, 0, 0, 255},     {50, 103, 112, 255});  -- red
		M2TWEOP.setRgbaTextColor({255, 247, 119, 255}, {183, 90, 149, 255});  -- yellow
		M2TWEOP.setRgbaTextColor({9, 76, 165, 255},    {234, 150, 204, 255}); -- blue
		M2TWEOP.setRgbaTextColor({0, 0, 0, 128},       {91, 91, 91, 128});    -- strat map shadows and tooltips background
	end
	*/
	tables.M2TWEOP.set_function("setRgbaTextColor", &gameHelpers::setRgbaTextColor);
	
	/***
	Enable display of debug information.
	@function M2TWEOP.enableDebugInfo
	@tparam bool enable main info
	@tparam bool enableBattle battle cursor info
	@tparam int infoType terrain info, 1 - 5
	@usage
	M2TWEOP.enableDebugInfo(true,false,3);
	*/
	tables.M2TWEOP.set_function("enableDebugInfo", &gameHelpers::enableDebugInfo);
	
	/***
	Enable EOP stratmap camera. Control: Keypad7 - left rotate, Keypad9 - right rotate, Keypad8 - reset rotate. Must be called in onPluginLoad(). 
	@function M2TWEOP.enableEopCamera
	@tparam bool enableCamera enable EOP stratmap camera
	@tparam float speedRotate camera rotation speed
	@tparam float speedMove camera move speed
	@tparam float speedZoom camera zoom speed
	@tparam bool resetRotate camera rotation when transition to battle(on pressing the "prebattle_fight_button")
	@usage
	function onPluginLoad()
		M2TWEOP.enableEopCamera(true, 0.25, 0.5, 0.25, false);
	end
	*/
	tables.M2TWEOP.set_function("enableEopCamera", &gameHelpers::enableEopCamera);
	
	/***
	View tactical map at the specified coordinates.
	@function M2TWEOP.viewTacticalMap
	@tparam int xCoord x coord of the tile
	@tparam int yCoord y coord of the tile
	@usage
	M2TWEOP.viewTacticalMap(189, 261);
	*/
	tables.M2TWEOP.set_function("viewTacticalMap", &stratMapHelpers::viewTacticalMap);
	
	/***
	Get modifiers for minor settlements for income and growth.
	@function M2TWEOP.getMinorSettlementBalance
	@treturn minorSettlementBalance modifiers
	@usage
		local modifiers = M2TWEOP.getMinorSettlementBalance()
	*/
	tables.M2TWEOP.set_function("getMinorSettlementBalance", &minorSettlementDb::getModifiers);
	
	/***
	Generate sprites for a battle model entry in the bmdb. There needs to be a export/unit_sprites folder in your vanilla Medieval II directory. The game will close after generating the sprites.
	@function M2TWEOP.generateSprite
	@tparam string modelName
	@usage
		M2TWEOP.generateSprite("peasants")
	*/
	tables.M2TWEOP.set_function("generateSprite", &gameHelpers::generateSprite);
	
	/***
	Get EOP Phalanx Options
	@function M2TWEOP.getPhalanxOptions
	@treturn phalanxOptions options
	@usage
		local options = M2TWEOP.getPhalanxOptions()
	*/
	tables.M2TWEOP.set_function("getPhalanxOptions", &phalanxOptions::getInstance);
	
	/***
	Get the move cost of a ground type.
	@function M2TWEOP.getGroundTypeMoveCost
	@tparam int groundType
	@treturn float moveCost
	@usage
		local cost = M2TWEOP.getGroundTypeMoveCost(strategyGroundType.hills)
	*/
	tables.M2TWEOP.set_function("getGroundTypeMoveCost", &stratMapHelpers::getGroundTypeMoveCost);
	
	/***
	Set the move cost of a ground type.
	@function M2TWEOP.setGroundTypeMoveCost
	@tparam int groundType
	@tparam float moveCost
	@usage
		M2TWEOP.setGroundTypeMoveCost(strategyGroundType.hills, 11.0)
	*/
	tables.M2TWEOP.set_function("setGroundTypeMoveCost", &stratMapHelpers::setGroundTypeMoveCost);
	
	/***
	Add a banner symbol. Add them onCampaignMapLoaded or later!
	@function M2TWEOP.addBanner
	@tparam string name
	@tparam string filePath starting from mods, path to the tga file containing the symbol. You need to add this file to descr_standards.txt so the game loads it!
	@tparam float topLeftX As percentage of the picture width, for example 0.5 for the middle
	@tparam float topLeftY As percentage of the picture width, for example 0.5 for the middle
	@tparam float bottomRightX As percentage of the picture width, for example 0.5 for the middle
	@tparam float bottomRightY As percentage of the picture width, for example 0.5 for the middle
	@usage
		   M2TWEOP.addBanner("Bandits_Banner", "mods/ago_beta/data/banners/symbols10.tga", 0.0, 0.0, 0.5, 0.5)
	*/
	tables.M2TWEOP.set_function("addBanner", &eopBannerSymbols::addBanner);
	
	/***
	Fire any script command available from the game. It is always just 2 parameters in the function, the command name and all the arguments as 1 string in the second parameter.
	Do not use inc_counter, set_counter, declare_counter! they crash!
	@function M2TWEOP.scriptCommand
	@tparam string command
	@tparam string args
	@usage
	M2TWEOP.scriptCommand("give_everything_to_faction", "france england false")
	M2TWEOP.scriptCommand("send_character_off_map", "Rufus")

	-- Multiline commands and using variables in command strings
	local facName="hre"
	M2TWEOP.scriptCommand("set_faction_banner", string.format([[

		faction england

		banner %s

	end_set_faction_banner]], facName))
	*/
	tables.M2TWEOP.set_function("scriptCommand", &gameHelpers::scriptCommandLua);
	
	///M2TW
	//@section M2TW

	/***
	Global game structures.

	@tfield battleStruct battle
	@tfield campaignStruct campaign
	@tfield uiCardManager uiCardManager
	@tfield stratMap stratMap
	@tfield selectionInfo selectionInfo
	
	@table M2TW
	*/
	tables.M2TW = luaState.new_usertype<M2TW>("M2TW");
	tables.M2TW.set("battle", sol::property(&battleHelpers::getBattleData));
	tables.M2TW.set("campaign", sol::property(&campaignHelpers::getCampaignData));
	tables.M2TW.set("stratMap", sol::property(&stratMapHelpers::getStratMap));
	tables.M2TW.set("uiCardManager", sol::property(&gameUiHelpers::getUiCardManager));
	tables.M2TW.set("selectionInfo", sol::property(&campaignHelpers::getSelectionInfo));

	characterHelpers::addToLua(luaState);
	characterRecordHelpers::addToLua(luaState);
	factionHelpers::addToLua(luaState);
	settlementHelpers::addToLua(luaState);
	fortHelpers::addToLua(luaState);
	armyHelpers::addToLua(luaState);
	campaignAi::addToLua(luaState);
	rebels::addToLua(luaState);
	return &luaState;
}

void luaPlugin::initCampaign()
{
	stratMapHelpers::addToLua(luaState);
	campaignHelpers::addToLua(luaState);
	buildingHelpers::addToLua(luaState);
	battleHelpers::addToLua(luaState);
	gameUiHelpers::addToLua(luaState);
	gameHelpers::addToLua(luaState);
	mapImageManager::addToLua(luaState);
}

void luaPlugin::checkLuaFunc(sol::function** lRef)
{
	if ((*lRef)->valid() == false)
		*lRef = nullptr;
}

void luaPlugin::fillHashMaps()
{
	const campaign* campaign = campaignHelpers::getCampaignData();
	if (!campaign)
		return;
	for (int i = 0; i < campaign->factionCount; i++)
	{
		if (const auto faction = campaign->factionsSortedByTurnOrder[i])
			factions.insert_or_assign(std::string(faction->factionRecord->facName), faction->factionID);
	}
	const auto stratMap = stratMapHelpers::getStratMap();
	if (!stratMap || !stratMap->isOpen)
		return;
	for (int i = 0; i < stratMap->regionsNum; i++)
	{
		const auto region = &stratMap->regions[i];
		if (region)
			regions.insert_or_assign(std::string(region->regionName), i);
		const int settCount = region->settlementCount();
		for (int j = 0; j < settCount; j++)
		{
			if (const auto settlement = region->getSettlement(j); settlement && settlement->name)
				settlements.insert_or_assign(std::string(settlement->name), i);
		}
	}
	for (int i = 0; i < stratMap->climates->climatesNum; i++)
	{
		if (auto climateName = gameHelpers::getClimateName2(i))
		{
			climateNames.insert_or_assign(i, climateName);
			climateIndex.insert_or_assign(std::string(climateName), i);
		}
	}
	fillHashMapsNonCampaign();
	hashLoaded = true;
	gameHelpers::logStringGame("Hashmaps filled");
}

void luaPlugin::clearHashMapsCampaign()
{
	factions.clear();
	regions.clear();
	settlements.clear();
	climateNames.clear();
	climateIndex.clear();
	hashLoaded = false;
}

void luaPlugin::fillHashMapsNonCampaign()
{
	for (int i = 0; i < gameHelpers::getReligionCount(); i++)
	{
		if (auto religionName = gameHelpers::getReligionName2(i))
		{
			religionNames.insert_or_assign(i, religionName);
			religionIndex.insert_or_assign(std::string(religionName), i);
		}
	}
	const auto cultureDb = cultures::getCultureDb();
	for (int i = 0; i < cultureDb->culturesCount; i++)
	{
		const auto culture = &cultureDb->cultures[i];
		cultureNames.insert_or_assign(culture->cultureID, culture->cultureName);
		cultureIndex.insert_or_assign(std::string(culture->cultureName), culture->cultureID);
	}
	const auto edb = eopBuildings::getEdb();
	const int entryNum = edb->getBuildingNum();
	for (int i = 0; i < entryNum; i++)
	{
		const auto building = edb->buildings.get(i);
		buildings.insert_or_assign(std::string(building->type), building->buildingID);
		const int levelNum = building->buildingLevelCount;
		for (int j = 0; j < levelNum; j++)
		{
			const auto level = &building->levels[j];
			buildingLevels.insert_or_assign(std::string(level->name), j);
			buildingLevelLines.insert_or_assign(std::string(level->name), building->buildingID);
		}
	}
	hashNonCampaignLoaded = true;
}

void luaPlugin::fillHashMapsVnv()
{
	const auto traitsDb = characterRecordHelpers::getTraitDb();
	const auto ancDb = characterRecordHelpers::getAncillaryDb();
	if (!traitsDb || !ancDb)
		return;
	const int traitNum = traitsDb->traitsNum;
	const int ancNum = ancDb->ancillariesNum;
	if (traitNum == 0 || ancNum == 0)
		return;
	for (int i = 0; i < traitNum; i++)
	{
		const auto trait = &traitsDb->traits[i];
		traits.insert_or_assign(std::string(trait->name), i);
	}
	for (int i = 0; i < ancNum; i++)
	{
		const auto anc = &ancDb->ancillaries[i];
		ancillaries.insert_or_assign(std::string(anc->ancName), i);
	}
	hashVnvLoaded = true;
}
