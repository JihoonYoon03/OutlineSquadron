"""UE 5.9 Editor Python Script:
1. Safely moves existing Ship DataAssets & L_Dev_Yoon into /Game/Yoon_Ship/ preserving references.
2. Creates/updates all 7 starter ship module DataAssets from Shared/Data/Tables/ship_modules.json.
3. Configures L_Dev_Yoon WorldSettings GameMode (OSShipBuilderGameMode) and registers all 7 modules on OSShipBuilder.
"""

import json
import pathlib
import unreal as u

ROOT_DIR = pathlib.Path(__file__).resolve().parent.parent
MODULES_JSON = ROOT_DIR / "Shared" / "Data" / "Tables" / "ship_modules.json"

DEST_MODULES_DIR = "/Game/Yoon_Ship/Data/ShipModules"
DEST_MAPS_DIR = "/Game/Yoon_Ship/Maps/Dev"

LEGACY_MOVES = [
    ("/Game/Data/ShipModules/DA_Cockpit", f"{DEST_MODULES_DIR}/DA_Cockpit"),
    ("/Game/Data/ShipModules/DA_Generator", f"{DEST_MODULES_DIR}/DA_Generator"),
    ("/Game/Data/ShipModules/DA_Thruster_Main", f"{DEST_MODULES_DIR}/DA_Thruster_Main"),
    ("/Game/Maps/Dev/L_Dev_Yoon", f"{DEST_MAPS_DIR}/L_Dev_Yoon"),
]

# Mapping from ship_modules.json "id" to DataAsset asset name
ID_TO_ASSET_NAME = {
    "Cockpit": "DA_Cockpit",
    "Generator": "DA_Generator",
    "Thruster": "DA_Thruster_Main",
    "Weapon_Cannon": "DA_Weapon_Cannon",
    "Armor_Basic": "DA_Armor_Basic",
    "Storage_Cargo": "DA_Storage_Cargo",
    "Docking_Port": "DA_Docking_Port",
}

CATEGORY_MAP = {
    "Generator": u.OSModuleCategory.GENERATOR,
    "Thruster": u.OSModuleCategory.THRUSTER,
    "Weapon": u.OSModuleCategory.WEAPON,
    "Storage": u.OSModuleCategory.STORAGE,
    "Utility": u.OSModuleCategory.UTILITY,
    "Armor": u.OSModuleCategory.ARMOR,
    "Interior": u.OSModuleCategory.INTERIOR,
    "Docking": u.OSModuleCategory.DOCKING,
}

MANUFACTURER_MAP = {
    "Balanced": u.OSManufacturer.BALANCED,
    "Heavy": u.OSManufacturer.HEAVY,
    "Light": u.OSManufacturer.LIGHT,
    "RapidFire": u.OSManufacturer.RAPID_FIRE,
    "HighImpact": u.OSManufacturer.HIGH_IMPACT,
}


def run():
    eas = u.get_editor_subsystem(u.EditorAssetSubsystem)
    asset_tools = u.AssetToolsHelpers.get_asset_tools()

    eas.make_directory(DEST_MODULES_DIR)
    eas.make_directory(DEST_MAPS_DIR)

    # 1. Move legacy assets safely using UE EditorAssetSubsystem
    for src, dst in LEGACY_MOVES:
        if eas.does_asset_exist(src) and not eas.does_asset_exist(dst):
            ok = eas.rename_asset(src, dst)
            u.log(f"[YOON_SETUP] Move {src} -> {dst}: {ok}")
            if not ok:
                raise RuntimeError(f"Failed to move asset {src} -> {dst}")

    # Clean up empty legacy folders if possible
    for legacy_dir in ("/Game/Data/ShipModules", "/Game/Data", "/Game/Maps/Dev", "/Game/Maps"):
        if eas.does_directory_exist(legacy_dir):
            remaining = eas.list_assets(legacy_dir, recursive=True, include_folder=False)
            if not remaining:
                eas.delete_directory(legacy_dir)
                u.log(f"[YOON_SETUP] Deleted empty directory: {legacy_dir}")

    # 2. Load Shared/Data/Tables/ship_modules.json and create/sync all 7 DataAssets
    entries = json.loads(MODULES_JSON.read_text(encoding="utf-8"))
    factory = u.DataAssetFactory()
    factory.set_editor_property("data_asset_class", u.OSModuleDataAsset.static_class())

    module_assets = []
    for entry in entries:
        mod_id = entry["id"]
        asset_name = ID_TO_ASSET_NAME.get(mod_id, f"DA_{mod_id}")
        asset_path = f"{DEST_MODULES_DIR}/{asset_name}"

        if eas.does_asset_exist(asset_path):
            da = eas.load_asset(asset_path)
            u.log(f"[YOON_SETUP] Loaded existing DataAsset: {asset_path}")
        else:
            da = asset_tools.create_asset(asset_name, DEST_MODULES_DIR, u.OSModuleDataAsset, factory)
            if not da:
                raise RuntimeError(f"Failed to create DataAsset: {asset_path}")
            u.log(f"[YOON_SETUP] Created DataAsset: {asset_path}")

        gs = entry["gridSize"]
        td = entry["localThrustDirection"]

        da.set_editor_property("module_id", mod_id)
        da.set_editor_property("display_name", u.Text(entry["displayName"]))
        da.set_editor_property("category", CATEGORY_MAP[entry["category"]])
        da.set_editor_property("manufacturer", MANUFACTURER_MAP[entry["manufacturer"]])
        da.set_editor_property("tier", int(entry["tier"]))
        da.set_editor_property("grid_size", u.IntVector(int(gs["x"]), int(gs["y"]), int(gs["z"])))
        da.set_editor_property("mass", float(entry["mass"]))
        da.set_editor_property("max_hp", float(entry["maxHP"]))
        da.set_editor_property("power_generation", float(entry["powerGeneration"]))
        da.set_editor_property("power_consumption", float(entry["powerConsumption"]))
        da.set_editor_property("local_thrust_direction", u.Vector(float(td["x"]), float(td["y"]), float(td["z"])))
        da.set_editor_property("thrust_force", float(entry["thrustForce"]))
        da.set_editor_property("cargo_capacity", float(entry["cargoCapacity"]))

        if not eas.save_loaded_asset(da, False):
            raise RuntimeError(f"Failed to save DataAsset: {asset_path}")
        module_assets.append(da)

    # 3. Configure L_Dev_Yoon level GameMode and OSShipBuilder registered_modules
    level_path = f"{DEST_MAPS_DIR}/L_Dev_Yoon"
    les = u.get_editor_subsystem(u.LevelEditorSubsystem)
    if not les.load_level(level_path):
        raise RuntimeError(f"Failed to load level: {level_path}")

    ues = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    world = ues.get_editor_world()
    settings = world.get_world_settings()

    gm_class = u.load_class(None, "/Script/OutlineSquadron.OSShipBuilderGameMode")
    if not gm_class:
        raise RuntimeError("Could not load /Script/OutlineSquadron.OSShipBuilderGameMode")
    settings.set_editor_property("default_game_mode", gm_class)

    eas_actors = u.get_editor_subsystem(u.EditorActorSubsystem)
    builders = [a for a in eas_actors.get_all_level_actors() if isinstance(a, u.OSShipBuilder)]
    if builders:
        builder = builders[0]
        u.log(f"[YOON_SETUP] Found existing OSShipBuilder: {builder.get_name()}")
    else:
        builder = eas_actors.spawn_actor_from_class(u.OSShipBuilder, u.Vector(0.0, 0.0, 200.0))
        u.log(f"[YOON_SETUP] Spawned OSShipBuilder: {builder.get_name()}")

    builder.set_editor_property("registered_modules", module_assets)

    if not les.save_current_level():
        raise RuntimeError(f"Failed to save level: {level_path}")

    # 4. Clean up now-unreferenced legacy redirectors in /Game/Data/ShipModules
    for src, _ in LEGACY_MOVES:
        if src.startswith("/Game/Data/") and eas.does_asset_exist(src):
            refs = eas.find_package_referencers_for_asset(src, load_assets_to_confirm=False)
            u.log(f"[YOON_SETUP] Legacy redirector {src} referencers={len(refs)}")
            if len(refs) == 0:
                deleted = eas.delete_asset(src)
                u.log(f"[YOON_SETUP] Deleted legacy redirector {src}: {deleted}")

    for legacy_dir in ("/Game/Data/ShipModules", "/Game/Data", "/Game/Maps/Dev", "/Game/Maps"):
        if eas.does_directory_exist(legacy_dir):
            remaining = eas.list_assets(legacy_dir, recursive=True, include_folder=False)
            if not remaining:
                eas.delete_directory(legacy_dir)
                u.log(f"[YOON_SETUP] Deleted empty directory: {legacy_dir}")

    u.log(f"[YOON_SETUP] SUCCESS! Configured {len(module_assets)} modules on {level_path}")


if __name__ == "__main__":
    run()
