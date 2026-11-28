"""Shared conversion and readback checks for original Three world-space instance records."""
import unreal as ue


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def transform(row):
    # B*M*B^-1, with B(x,y,z)=(x,z,y); UE stores basis vectors in rows.
    def axis(i):
        return ue.Plane(row[i], row[i+2], row[i+1], 0)
    return ue.Matrix(axis(0), axis(8), axis(4), ue.Plane(100*row[12], 100*row[14], 100*row[13], 1)).transform()


def component(label, matches, verify_only):
    if matches:
        actor, = matches
        comp, = actor.get_components_by_class(ue.InstancedStaticMeshComponent)
        return comp
    require(not verify_only, 'Missing ' + label)
    actor = ue.get_editor_subsystem(ue.EditorActorSubsystem).spawn_actor_from_class(ue.Actor, ue.Vector())
    actor.set_actor_label(label)
    subsystem = ue.get_engine_subsystem(ue.SubobjectDataSubsystem)
    parent = subsystem.k2_gather_subobject_data_for_instance(actor)[0]
    _, reason = subsystem.add_new_subobject(ue.AddNewSubobjectParams(parent_handle=parent, new_class=ue.InstancedStaticMeshComponent))
    comps = actor.get_components_by_class(ue.InstancedStaticMeshComponent)
    require(len(comps) == 1, f'Cannot create saved ISM: {reason}')
    return comps[0]


def fill(comp, group, mesh, mat):
    comp.modify()
    comp.clear_instances()
    comp.set_static_mesh(mesh)
    comp.set_material(0, mat)
    comp.set_editor_property('cast_shadow', group['castShadow'])
    comp.set_collision_enabled(ue.CollisionEnabled.NO_COLLISION)
    comp.set_num_custom_data_floats(3)
    rows = group['instances']
    comp.add_instances([transform(row) for row in rows], False, True, False)
    for i, row in enumerate(rows):
        for j, value in enumerate(row[16:]):
            require(comp.set_custom_data_value(i, j, value, i == len(rows)-1 and j == 2), 'Cannot write RGB')


def verify(comp, g, mesh, mat):
    rows = g['instances']
    require(comp.static_mesh == mesh and comp.get_material(0) == mat, 'Wrong prototype or material')
    require(comp.get_instance_count() == len(rows), 'Wrong count: ' + g['key'])
    colors = list(comp.get_editor_property('per_instance_sm_custom_data'))
    require(len(colors) == 3 * len(rows), 'Missing custom data')
    max_pos = max_rgb = 0.
    for i, row in enumerate(rows):
        tr = comp.get_instance_transform(i, world_space=True)
        # Independently transform origin and three local 1 m basis endpoints. A center-only
        # check misses swapped axes, mirrored leaf faces, rotations and non-uniform scales.
        for offset, probe in [(None, (0,0,0)), (0,(100,0,0)), (4,(0,0,100)), (8,(0,100,0))]:
            actual = tr.transform_location(ue.Vector(*probe))
            expected = [100*(row[12+j]+(row[offset+j] if offset is not None else 0)) for j in (0,2,1)]
            max_pos = max(max_pos, *(abs(v-e) for v,e in zip((actual.x,actual.y,actual.z), expected)))
        max_rgb = max(max_rgb, *(abs(colors[3*i+j]-row[16+j]) for j in range(3)))
    require(max_pos < .01 and max_rgb < 1.e-6, f'{g["key"]}: transform or RGB drift {max_pos}, {max_rgb}')
    ue.log(f'SCATTER_CHECK {g["key"]}: {len(rows)} instances, max_coord_error_cm={max_pos:.7f}, max_rgb_error={max_rgb:.8f}')

