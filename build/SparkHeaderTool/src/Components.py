from dataclasses import dataclass
from src import Namespace
import os
from src import Log

@dataclass
class ComponentFile:
    path: str
    name: str
    namespace: str
    dev_only: bool
    editor_only: bool

def ProcessComponent(components, path, class_stack):
    type = class_stack[-1].name
    namespace = class_stack[-1].namespace
    dev_only = class_stack[-1].dev_only
    editor_only = class_stack[-1].editor_only
    components.append(ComponentFile(os.path.abspath(path), type, namespace, dev_only, editor_only))

def ProcessSingletonComponent(components, path, class_stack):
    type = class_stack[-1].name
    namespace = class_stack[-1].namespace
    dev_only = class_stack[-1].dev_only
    editor_only = class_stack[-1].editor_only
    components.append(ComponentFile(os.path.abspath(path), type, namespace, dev_only, editor_only))

def IsLibraryModule(module):
    return module in ("engine", "editor")

def IsInSourceDir(path, source_dir):
    return path.startswith(os.path.abspath(source_dir) + os.sep)

def WriteIfChanged(output_path, contents, files_accounted_for):
    files_accounted_for.add(os.path.abspath(output_path))
    os.makedirs(os.path.dirname(output_path), exist_ok=True)
    existing_contents = ""
    if os.path.isfile(output_path):
        with open(output_path, "r") as input_handle:
            existing_contents = input_handle.read()
    if existing_contents != contents:
        Log.Msg(f"{os.path.basename(output_path)} generating...")
        with open(output_path, "w+") as output_handle:
            output_handle.write(contents)

def RegistrationSource(header_includes, function_name, components):
    cpp = header_includes
    for component in components:
        cpp += "#include \"" + component.path + "\"\n"
    cpp += "\nnamespace " + function_name[0] + "\n{\n\t"
    cpp += "void " + function_name[1] + "([[maybe_unused]] " + function_name[2] + "* world)\n\t{\n"
    for component in components:
        name = ""
        if len(component.namespace) > 0:
            name += component.namespace + "::"
        name += component.name
        if component.dev_only:
            cpp += "#if WITH_DEV_ONLY_CLASSES\n"
        if component.editor_only:
            cpp += "#if WITH_EDITOR_ONLY_CLASSES\n"
        cpp += f"\t\tworld->RegisterComponent<{name}>();\n"
        if component.editor_only:
            cpp += "#endif\n"
        if component.dev_only:
            cpp += "#endif\n"
    cpp += "\t}\n"
    cpp += "}\n"
    return cpp

def WriteComponentsFile(components, source_dirs, files_accounted_for):
    library_components = list(components)

    for source_dir in source_dirs:
        source_dir = source_dir.strip().rstrip("/\\")
        module = os.path.basename(os.path.dirname(source_dir))
        if IsLibraryModule(module):
            continue

        module_components = [component for component in components if IsInSourceDir(component.path, source_dir)]
        library_components = [component for component in library_components if component not in module_components]

        output_dir = source_dir + "/generated/"
        header = f"#pragma once\n\nnamespace se\n{{\n\tnamespace ecs\n\t{{\n\t\tclass World;\n\t}}\n\tvoid {module}_RegisterComponents(ecs::World* world);\n}}"
        WriteIfChanged(output_dir + "Components.generated.h", header, files_accounted_for)

        includes = "#include \"spark.h\"\n#include \"engine/ecs/World.h\"\n"
        cpp = RegistrationSource(includes, ("se", f"{module}_RegisterComponents", "ecs::World"), module_components)
        WriteIfChanged(output_dir + "Components.generated.cpp", cpp, files_accounted_for)

    output_dir = "../../engine/src/generated/"
    header = f"#pragma once\n\nnamespace se::ecs\n{{\n\tstatic constexpr size_t NumComponents = {len(components)};\n\tclass World;\n\tvoid RegisterComponents(World* world);\n}}"
    WriteIfChanged(output_dir + "Components.generated.h", header, files_accounted_for)

    includes = "#include \"Components.generated.h\"\n#include \"spark.h\"\n#include \"engine/reflect/Reflect.h\"\n"
    cpp = RegistrationSource(includes, ("se::ecs", "RegisterComponents", "World"), library_components)
    WriteIfChanged(output_dir + "Components.generated.cpp", cpp, files_accounted_for)
