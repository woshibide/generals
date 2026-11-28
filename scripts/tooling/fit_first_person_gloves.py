"""Fit the editable Blender glove artwork to a posed pair of indexed arm surfaces.

Call fit_gloves(glove, sleeve, side) inside Blender, after skinning the CC0
arms and before glTF export. Both input meshes use the original vertex order
of the respective Glove and Sleeve primitives in Zee Dot Weapons' arms rig.
The function returns the additional mesh objects for selection-only exporters.
"""
from pathlib import Path

import bpy
from mathutils import Vector


TEMPLATE = Path(__file__).resolve().parents[2] / "assets/first-person/source/FieldGlove.blend"
PANELS = ("Knuckle guards", "Finger guards", "Cuff band", "Closure tab")
REFERENCES = ("Glove form", "Sleeve form", *PANELS)


def load_templates():
    existing = {obj.get("fit_template_name"): obj for obj in bpy.data.objects
                if obj.get("fit_template_name") in REFERENCES}
    if len(existing) == len(REFERENCES):
        return existing
    with bpy.data.libraries.load(str(TEMPLATE), link=False) as (source, dest):
        dest.objects = [name for name in REFERENCES if name not in existing]
    for name, obj in zip([name for name in REFERENCES if name not in existing], dest.objects):
        obj["fit_template_name"] = name
        existing[name] = obj
    return existing


def surface_uv(shell, template):
    mesh = shell.data
    reference = template.data
    if len(mesh.vertices) != len(reference.vertices):
        raise ValueError(f"{shell.name} requires {len(reference.vertices)} ordered source vertices")
    source_uv = reference.uv_layers.active
    faces = {}
    for poly in reference.polygons:
        corners = {reference.loops[i].vertex_index: tuple(source_uv.data[i].uv)
                   for i in poly.loop_indices}
        faces[tuple(sorted(corners))] = corners
    dest_uv = mesh.uv_layers.active or mesh.uv_layers.new(name="Fabric")
    for poly in mesh.polygons:
        corners = faces[tuple(sorted(poly.vertices))]
        for loop in poly.loop_indices:
            dest_uv.data[loop].uv = corners[mesh.loops[loop].vertex_index]
    mesh.materials.clear()
    mesh.materials.append(reference.materials[0])


def fit_gloves(glove, sleeve, side):
    if side not in ("left", "right"):
        raise ValueError("side must be 'left' or 'right'")
    refs = load_templates()
    surface_uv(glove, refs["Glove form"])
    surface_uv(sleeve, refs["Sleeve form"])

    # Ease the folds into the sleeve silhouette without changing the wrist seam.
    creases = refs["Sleeve form"].data.attributes["crease_mm"].data
    sleeve_normals = [vertex.normal.copy() for vertex in sleeve.data.vertices]
    for vertex, normal, fold in zip(sleeve.data.vertices, sleeve_normals, creases):
        vertex.co += normal * (fold.value * 0.001)
    sleeve.data.update()

    # Left and right skins can both have their positions baked into the mesh.
    # Use face winding to detect reflection independently of object transforms.
    reference_face = tuple(refs["Glove form"].data.polygons[0].vertices)
    face = next(tuple(p.vertices) for p in glove.data.polygons
                if set(p.vertices) == set(reference_face))
    reverse = face[(face.index(reference_face[0]) + 1) % 3] != reference_face[1]

    vertices = glove.data.vertices
    outputs = []
    for name in PANELS:
        source = refs[name].data
        mesh = source.copy()
        target = bpy.data.objects.new(f"{side.capitalize()} {name.lower()}", mesh)
        glove.users_collection[0].objects.link(target)
        target.parent = glove
        indices = source.attributes["bind_indices"].data
        weights = source.attributes["bind_weights"].data
        relief = source.attributes["relief_mm"].data
        for vertex, idx, mix, height in zip(mesh.vertices, indices, weights, relief):
            triangle = [vertices[round(i)] for i in idx.vector]
            point = sum((v.co * w for v, w in zip(triangle, mix.vector)), Vector())
            normal = sum((v.normal * w for v, w in zip(triangle, mix.vector)), Vector()).normalized()
            vertex.co = point + normal * (height.value * 0.001)
        for attr in ("bind_indices", "bind_weights", "relief_mm"):
            mesh.attributes.remove(mesh.attributes[attr])
        if reverse:
            mesh.flip_normals()
        mesh.update()
        outputs.append(target)
    return outputs
