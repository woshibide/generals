"""Rebuild the Zero Hour viewmodel archive using Blender, OpenSAGE and ImageMagick."""
import argparse
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

import bpy
from mathutils import Vector


ASSETS = Path(__file__).resolve().parents[2] / "assets" / "first-person"

# Each source uses glTF metres. The exporter needs a unit-length rifle with
# its origin at the butt and its sight line at z=0. The laptop uses its hinge.
# Tuples give (Blender forward, Blender up, physical length or laptop width).
MODEL_FRAMES = {
    "FPRifle": (-0.42942, 0.12496, 0.8588),
    "FPAKRifle": (-0.43826, 0.12859, 0.8765),
    "FPGunner": (-0.47942, 0.10467, 0.9588),
    "FPSniper": (-0.61549, 0.07176, 1.231),
    "FPLaptop": (0.073, 0.0165, 0.335),
}


def srgb(linear):
    return 12.92 * linear if linear <= 0.0031308 else 1.055 * linear ** (1 / 2.4) - 0.055


def diffuse_texture(image, directory):
    content = image.packed_file.data if image.packed_file else Path(bpy.path.abspath(image.filepath)).read_bytes()
    tag = "fp" + hashlib.sha256(content).hexdigest()[:10]
    destination = directory / (tag + ".dds")
    if not destination.exists():
        subprocess.run([
            "magick", "-", "-strip", "-alpha", "off", "-resize", "1024x1024>",
            "-define", "dds:compression=dxt1", str(destination),
        ], input=content, check=True)

    # The W3D convention names a TGA. The engine selects the mipmapped DDS.
    name = tag + ".tga"
    return bpy.data.images.get(name) or bpy.data.images.new(name, width=1, height=1)


def native_material(source, texture_dir):
    principled = next(node for node in source.node_tree.nodes if node.type == "BSDF_PRINCIPLED")
    base_color = principled.inputs["Base Color"]
    texture = next((link.from_node.image for link in base_color.links
                    if link.from_node.type == "TEX_IMAGE"), None)
    rgb = (1.0, 1.0, 1.0) if texture else tuple(srgb(c) for c in base_color.default_value[:3])
    material = bpy.data.materials.new("fp_" + source.name)
    material.use_nodes = True
    shader = material.node_tree.nodes.get("Principled BSDF")
    # OpenSAGE reads the emission colour directly, even at zero emission strength.
    emission = 0.72 if source.name == "Display" else 0.0
    shader.inputs["Emission Color"].default_value = (emission, emission, emission, 1)
    material.diffuse_color = (*rgb, 1)
    material.ambient = (*rgb, 1)
    material.specular = (0.04, 0.04, 0.04)
    if texture:
        node = material.node_tree.nodes.new("ShaderNodeTexImage")
        node.image = diffuse_texture(texture, texture_dir)
        material.node_tree.links.new(node.outputs["Color"], shader.inputs["Base Color"])
    return material


class Surface:
    """One fixed-function material per W3D submesh, preserving UV and normal seams."""

    def __init__(self):
        self.vertices = {}
        self.faces = []

    def add_triangle(self, corners):
        indices = tuple(self.vertices.setdefault(corner, len(self.vertices)) for corner in corners)
        if len(set(indices)) == 3:
            self.faces.append(indices)

    def create_mesh(self, name, material):
        positions, normals, uv_coords = zip(*self.vertices)
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(positions, [], self.faces, shade_flat=False)
        mesh.update()
        uv_layer = mesh.uv_layers.new()
        for loop in mesh.loops:
            uv_layer.data[loop.index].uv = uv_coords[loop.vertex_index]
        mesh.normals_split_custom_set_from_vertices(normals)
        mesh.materials.append(material)
        bpy.context.collection.objects.link(bpy.data.objects.new(name, mesh))


def gather_surfaces(objects, frame):
    forward, height, scale = frame
    origin = Vector((0, forward, height))
    surfaces = {}
    deps = bpy.context.evaluated_depsgraph_get()
    for obj in objects:
        if obj.type != "MESH" or obj.name == "LOD":
            continue
        evaluated = obj.evaluated_get(deps)
        mesh = evaluated.to_mesh()
        mesh.calc_loop_triangles()
        transform = evaluated.matrix_world
        normal_transform = transform.to_3x3().inverted().transposed()
        uv_layer = mesh.uv_layers.active
        for triangle in mesh.loop_triangles:
            material = mesh.materials[triangle.material_index]
            if material not in surfaces:
                surfaces[material] = Surface()
            corners = []
            for index in triangle.loops:
                vertex = mesh.vertices[mesh.loops[index].vertex_index]
                p = (transform @ vertex.co - origin) / scale
                n = (normal_transform @ mesh.corner_normals[index].vector).normalized()
                uv = tuple(uv_layer.data[index].uv) if uv_layer else (0.0, 0.0)
                corners.append(((p.y, -p.x, p.z), (n.y, -n.x, n.z), uv))
            surfaces[material].add_triangle(corners)
        evaluated.to_mesh_clear()
    return surfaces


def export_model(name, frame, root):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(ASSETS / "source" / (name + ".glb")))
    original = list(bpy.context.scene.objects)
    surfaces = gather_surfaces(original, frame)
    for obj in original:
        bpy.data.objects.remove(obj, do_unlink=True)
    for index, (source, surface) in enumerate(surfaces.items()):
        surface.create_mesh(f"Part{index:02}", native_material(source, root / "Art/Textures"))
    bpy.context.view_layer.update()
    target = root / "Art/W3D" / (name + ".w3d")
    result = bpy.ops.export_mesh.westwood_w3d(
        filepath=str(target), file_format="W3D", export_mode="HM", force_vertex_materials=True,
    )
    if "FINISHED" not in result or not target.is_file():
        raise RuntimeError(f"Could not export {name}")


def write_archive(root, output):
    files = {str(p.relative_to(root)).replace("/", "\\"): p for p in root.rglob("*") if p.is_file()}
    files["Art\\FirstPersonCredits.txt"] = ASSETS / "README.md"
    files["Art\\FirstPersonLicense.txt"] = ASSETS / "CC0-1.0.txt"
    entries = [(name.encode("ascii"), path) for name, path in sorted(files.items())]
    header_size = 16 + sum(9 + len(name) for name, _ in entries)
    offset = header_size
    directory = bytearray()
    for name, path in entries:
        length = path.stat().st_size
        directory.extend(struct.pack(">II", offset, length) + name + b"\0")
        offset += length
    # BIGF stores total size little-endian, directory offsets and counts big-endian.
    with tempfile.NamedTemporaryFile(dir=output.parent, delete=False) as archive:
        temp = Path(archive.name)
    try:
        with temp.open("wb") as archive:
            archive.write(b"BIGF" + struct.pack("<I", offset) + struct.pack(">II", len(entries), header_size))
            archive.write(directory)
            for _, path in entries:
                archive.write(path.read_bytes())
        temp.chmod(0o644)
        os.replace(temp, output)
    finally:
        temp.unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("opensage", type=Path, help="checkout of OpenSAGE.BlenderPlugin with submodules")
    parser.add_argument("--output", type=Path, default=ASSETS / "GeneralsXFirstPerson.big")
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    sys.path.insert(0, str(args.opensage.resolve()))
    import io_mesh_w3d
    io_mesh_w3d.register()
    with tempfile.TemporaryDirectory() as scratch:
        root = Path(scratch)
        (root / "Art/W3D").mkdir(parents=True)
        (root / "Art/Textures").mkdir()
        for name, frame in MODEL_FRAMES.items():
            export_model(name, frame, root)
        write_archive(root, args.output.resolve())


if __name__ == "__main__":
    main()
