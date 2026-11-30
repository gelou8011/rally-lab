"""Run with the Unreal PythonScript commandlet to regenerate the hall and its sounds."""
import math
import os
import random
import struct
import wave

import unreal


def impact(path, voices, noise, length, seed):
    rng = random.Random(seed)
    rate = 44100
    data = bytearray()
    for i in range(round(rate * length)):
        t = i / rate
        tone = 0.0
        for start, freq, amplitude, decay in voices:
            u = t - start
            if u >= 0.0:
                tone += amplitude * min(1.0, u * 1600) * math.exp(-u * decay) * math.sin(2 * math.pi * freq * u)
        tone += noise * rng.uniform(-1, 1) * math.exp(-t * 230)
        data.extend(struct.pack("<h", int(28000 * math.tanh(tone))))
    with wave.open(path, "wb") as out:
        out.setparams((1, 2, rate, 0, "NONE", ""))
        out.writeframes(data)


assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)


def create_signal_material():
    path = "/Game/Materials/M_RallySignal"
    if assets.does_asset_exist(path):
        return
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        "M_RallySignal", "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew()
    )
    if not material:
        raise RuntimeError("Failed to create the signal material")
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("used_with_instanced_static_meshes", True)
    library = unreal.MaterialEditingLibrary
    tint = library.create_material_expression(material, unreal.MaterialExpressionVectorParameter)
    tint.set_editor_property("parameter_name", "Color")
    tint.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    if not library.connect_material_property(tint, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError("Failed to connect signal tint")
    library.recompile_material(material)
    if not assets.save_loaded_asset(material):
        raise RuntimeError("Failed to save the signal material")


create_signal_material()
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
if not assets.does_asset_exist("/Game/Maps/TrainingHall"):
    if not levels.new_level("/Game/Maps/TrainingHall", False):
        raise RuntimeError("Failed to create TrainingHall")
    # Provide a player start for standalone and packaged games.
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-273, 0, 161))
    if not levels.save_current_level():
        raise RuntimeError("Failed to save TrainingHall")

sounds = {
    "Paddle": ([(0, 810, 1.2, 65), (0, 1830, .65, 130), (.004, 410, .46, 92)], .64, .14),
    "Table": ([(0, 560, .95, 47), (0, 2440, .48, 110), (.005, 340, .56, 78)], .45, .16),
    "Net": ([(0, 164, .45, 45), (.008, 88, .26, 50)], .88, .14),
    "Target": ([(0, 784, .6, 15), (.065, 1174.66, .67, 12)], .02, .46),
    "Buy": ([(0, 523.25, .50, 18), (.065, 659.25, .50, 18), (.125, 1046.5, .55, 13)], 0, .5),
    "Bell": ([(0, 659.25, .63, 9), (0, 987.77, .28, 15), (.18, 783.99, .5, 10)], 0, .7),
}
# These sources can be regenerated on any checkout. UE records paths within the
# project relative to the asset package, including when the project is moved.
directory = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()),
                         "GeneratedAudio")
os.makedirs(directory, exist_ok=True)
jobs = []
for seed, (name, (voices, noise, length)) in enumerate(sounds.items()):
    filename = os.path.join(directory, name + ".wav")
    impact(filename, voices, noise, length, seed)
    job = unreal.AssetImportTask()
    for key, value in dict(filename=filename, destination_path="/Game/Audio", automated=True,
                           replace_existing=True, save=True).items():
        job.set_editor_property(key, value)
    jobs.append(job)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(jobs)
for job in jobs:
    if not job.get_editor_property("imported_object_paths"):
        raise RuntimeError("Failed to import " + job.get_editor_property("filename"))
unreal.log("RALLY_CONTENT_READY")
