"""Hill UI design development (2026-12-10): scene part.
Dry run by default; FC_UI_APPLY=1 applies and saves L_Hill.
Idempotent: every transform is derived from the ORIGINAL transforms recorded on the first run.
Touches only: Hill entry/deck/sky cameras + PlayerStart, Base return sign assembly (+ its two fill
lights), telescope assembly (+ fill light), deck selection volume, and new actors in folder Hill/UI_Develop.
Never touches vegetation, landscape, water/fire, Base or Lake maps."""
from pathlib import Path
import json, math, os, shutil, traceback
import unreal
TASK=Path(__file__).resolve().parent
PROJECT=Path('/Users/songyeawon/Desktop/HYU/2026_term2/InteractiveMultiMedia/Forest_Camp_20261114/Unreal/AcAmpealing_Hill/Hill/ForestCamp_UE54')
APPLY=os.environ.get('FC_UI_APPLY')=='1'
P=json.loads((TASK/'layout_params.json').read_text())
ORIG=TASK/'original_transforms.json'
REPORT=TASK/('apply_report.json' if APPLY else 'dryrun_report.json')
AS=unreal.get_editor_subsystem(unreal.EditorActorSubsystem);AL=unreal.EditorAssetLibrary;MEL=unreal.MaterialEditingLibrary
report=dict(apply=APPLY,saved=False,moved=[],created=[],materials=[],errors=[])
FOLDER='Hill/UI_Develop'
REBUILT=set()
MOVED=['ANCHOR_Hill_Arrival','Hill_PlayerStart','ANCHOR_Hill_Deck','ANCHOR_Hill_SkyView','HILL_BASECAMP_SIGN_PLACED',
       'L_Hill_Sign_Warm','FC_Hill_Base_Sign_Fill','HILL_TELESCOPE_PLACED','FC_Hill_Telescope_Fill','IA_Hill_Deck_Select']
PROTECTED_WORDS=('Water','Fire','Sassafras','Landscape','Scatter','Foliage')

def actors():return AS.get_all_level_actors()
def by(label):
    m=[a for a in actors() if a.get_actor_label()==label];assert len(m)==1,(label,len(m));return m[0]
def V(l):return unreal.Vector(*l)
def R(p,y,r=0):return unreal.Rotator(pitch=p,yaw=y,roll=r)
def xf(a):l=a.get_actor_location();r=a.get_actor_rotation();return dict(loc=[l.x,l.y,l.z],rot=[r.pitch,r.yaw,r.roll])
def ground(world,x,y):
    h=unreal.SystemLibrary.line_trace_single(world,V([x,y,6000]),V([x,y,1000]),unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,True,[],unreal.DrawDebugTrace.NONE,True)
    assert h,('no ground',x,y);return h.to_tuple()[4].z
def rot2(v,deg):
    c,s=math.cos(math.radians(deg)),math.sin(math.radians(deg));return [v[0]*c-v[1]*s,v[0]*s+v[1]*c]
def place(a,loc,rot=None):
    a.modify();a.set_actor_location(V(loc),False,True)
    if rot is not None:a.set_actor_rotation(R(*rot),False)
    report['moved'].append(dict(label=a.get_actor_label(),loc=[round(x,2) for x in loc],rot=rot))

def material(name,build):
    path='/Game/ForestCamp/Materials/Hill/'+name
    if APPLY and name in P.get('rebuild_materials',[]) and AL.does_asset_exist(path) and name not in REBUILT:
        REBUILT.add(name);AL.delete_asset(path)
    if AL.does_asset_exist(path):return unreal.load_asset(path)
    if not APPLY:report['materials'].append('would create '+path);return None
    m=unreal.AssetToolsHelpers.get_asset_tools().create_asset(name,'/Game/ForestCamp/Materials/Hill',unreal.Material,unreal.MaterialFactoryNew())
    build(m);MEL.recompile_material(m);AL.save_asset(path);report['materials'].append(path);return m
def emissive_unlit(color,strength):
    def b(m):
        m.set_editor_property('shading_model',unreal.MaterialShadingModel.MSM_UNLIT)
        c=MEL.create_material_expression(m,unreal.MaterialExpressionConstant3Vector,-400,0);c.set_editor_property('constant',unreal.LinearColor(*color,1))
        k=MEL.create_material_expression(m,unreal.MaterialExpressionScalarParameter,-400,150);k.set_editor_property('parameter_name','Intensity');k.set_editor_property('default_value',strength)
        mul=MEL.create_material_expression(m,unreal.MaterialExpressionMultiply,-200,50)
        MEL.connect_material_expressions(c,'',mul,'A');MEL.connect_material_expressions(k,'',mul,'B')
        MEL.connect_material_property(mul,'',unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    return b
def lit_color(color,rough):
    def b(m):
        c=MEL.create_material_expression(m,unreal.MaterialExpressionConstant3Vector,-400,0);c.set_editor_property('constant',unreal.LinearColor(*color,1))
        MEL.connect_material_property(c,'',unreal.MaterialProperty.MP_BASE_COLOR)
        r=MEL.create_material_expression(m,unreal.MaterialExpressionConstant,-400,150);r.set_editor_property('r',rough)
        MEL.connect_material_property(r,'',unreal.MaterialProperty.MP_ROUGHNESS)
    return b
def font_emissive(m):
    m.set_editor_property('shading_model',unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property('blend_mode',unreal.BlendMode.BLEND_MASKED)
    f=MEL.create_material_expression(m,unreal.MaterialExpressionFontSampleParameter,-500,100)
    f.set_editor_property('parameter_name','Font');f.set_editor_property('font',unreal.load_asset('/Engine/EngineFonts/RobotoDistanceField'));f.set_editor_property('font_texture_page',0)
    c=MEL.create_material_expression(m,unreal.MaterialExpressionConstant3Vector,-400,-100);c.set_editor_property('constant',unreal.LinearColor(1,.96,.88,1))
    k=MEL.create_material_expression(m,unreal.MaterialExpressionConstant,-400,-200);k.set_editor_property('r',3.0)
    mul=MEL.create_material_expression(m,unreal.MaterialExpressionMultiply,-200,-120)
    MEL.connect_material_expressions(c,'',mul,'A');MEL.connect_material_expressions(k,'',mul,'B')
    MEL.connect_material_property(mul,'',unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(f,'A',unreal.MaterialProperty.MP_OPACITY_MASK)

def spawn(cls,label,loc,rot=(0,0,0)):
    found=[a for a in actors() if a.get_actor_label()==label]
    if found:a=found[0]
    else:
        a=AS.spawn_actor_from_class(cls,V(loc),R(*rot));a.set_actor_label(label);report['created'].append(label)
    a.modify();a.set_folder_path(FOLDER);a.set_actor_location(V(loc),False,True);a.set_actor_rotation(R(*rot),False);return a
CUBE='/Engine/BasicShapes/Cube.Cube'
def box(label,center,size,yaw,mat):
    a=spawn(unreal.StaticMeshActor,label,center,(0,yaw,0));c=a.static_mesh_component;c.modify()
    c.set_mobility(unreal.ComponentMobility.MOVABLE);c.set_static_mesh(unreal.load_asset(CUBE))
    a.set_actor_scale3d(V([s/100 for s in size]))
    if mat:c.set_material(0,mat)
    c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION);c.set_cast_shadow(False);return a
def point(label,loc,lumens,radius,color=(1,.62,.30)):
    a=spawn(unreal.PointLight,label,loc);c=a.light_component;c.modify()
    c.set_mobility(unreal.ComponentMobility.MOVABLE);c.set_intensity_units(unreal.LightUnits.LUMENS);c.set_intensity(lumens)
    c.set_attenuation_radius(radius);c.set_cast_shadows(False);c.set_light_color(unreal.LinearColor(*color,1));return a

try:
    assert unreal.EditorLevelLibrary.load_level('/Game/Maps/L_Hill')
    world=unreal.EditorLevelLibrary.get_editor_world()
    for lab in MOVED:assert not any(w in lab for w in PROTECTED_WORDS),lab
    if ORIG.exists():orig=json.loads(ORIG.read_text())
    else:
        orig={lab:xf(by(lab)) for lab in MOVED}
        board=by('IA_Sign_Hill_BaseCamp_Select');o,e=board.get_actor_bounds(False);orig['_board_center']=[o.x,o.y,o.z]
        orig['_ground_sign']=ground(world,*orig['HILL_BASECAMP_SIGN_PLACED']['loc'][:2])
        c=by('IA_Hill_Deck_Select').get_component_by_class(unreal.BoxComponent);ex=c.get_editor_property('box_extent');orig['_deck_extent']=[ex.x,ex.y,ex.z]
        if APPLY:ORIG.write_text(json.dumps(orig,indent=1))
    report['original']=orig
    if APPLY:
        bk=TASK/'backups';bk.mkdir(exist_ok=True)
        if not (bk/'L_Hill_before_ui_develop.umap').exists():shutil.copy2(PROJECT/'Content/Maps/L_Hill.umap',bk/'L_Hill_before_ui_develop.umap')
    led=material('M_FC_Hill_StairLED',emissive_unlit((1,.56,.24),14.0))
    line=material('M_FC_Hill_ExitLine',emissive_unlit((1,.96,.88),2.5))
    textm=material('M_FC_Hill_ExitText',font_emissive)
    boardm=material('M_FC_Hill_ExitBoard',lit_color((.085,.045,.026),.62))
    with unreal.ScopedSlowTask(5,'Hill UI develop: layout, stair lights, EXIT sign') as slow:
        slow.make_dialog(True)
        with unreal.ScopedEditorTransaction('Hill UI design develop'):
            # 1. Entry framing: camera pulled back from the deck, sign close in the lower-right quadrant.
            slow.enter_progress_frame(1,'Entry framing and Base sign')
            E=P['entry'];D=E['deck_point'];C0=orig['ANCHOR_Hill_Arrival']['loc']
            u=[C0[0]-D[0],C0[1]-D[1]];L=math.hypot(*u);u=[u[0]/L,u[1]/L]
            cx,cy=D[0]+u[0]*E['distance'],D[1]+u[1]*E['distance'];cz=ground(world,cx,cy)+E['eye_height']
            to=[D[0]-cx,D[1]-cy,D[2]-cz];yaw_d=math.degrees(math.atan2(to[1],to[0]));pit_d=math.degrees(math.atan2(to[2],math.hypot(to[0],to[1])))
            cam_yaw=yaw_d+E['yaw_offset'];cam_pitch=pit_d+E['pitch_offset']
            entry=by('ANCHOR_Hill_Arrival');place(entry,[cx,cy,cz],(cam_pitch,cam_yaw,0))
            entry.get_component_by_class(unreal.CameraComponent).set_field_of_view(E['fov'])
            place(by('Hill_PlayerStart'),[cx,cy,cz],(cam_pitch,cam_yaw,0))
            s0=orig['HILL_BASECAMP_SIGN_PLACED'];syaw0=s0['rot'][1];dyaw=cam_yaw-orig['ANCHOR_Hill_Arrival']['rot'][1]
            local=rot2([orig['_board_center'][0]-s0['loc'][0],orig['_board_center'][1]-s0['loc'][1]],-syaw0)
            new_syaw=syaw0+dyaw
            f=[math.cos(math.radians(cam_yaw)),math.sin(math.radians(cam_yaw))];r=[-f[1],f[0]]
            bx=cx+f[0]*E['sign_forward']+r[0]*E['sign_right'];by_=cy+f[1]*E['sign_forward']+r[1]*E['sign_right']
            off=rot2(local,new_syaw);rx,ry=bx-off[0],by_-off[1]
            rz=ground(world,rx,ry)+(s0['loc'][2]-orig['_ground_sign'])-E.get('sign_sink',0)
            place(by('HILL_BASECAMP_SIGN_PLACED'),[rx,ry,rz],(0,new_syaw,0))
            for lab in ('L_Hill_Sign_Warm','FC_Hill_Base_Sign_Fill'):
                o=orig[lab]['loc'];d=rot2([o[0]-s0['loc'][0],o[1]-s0['loc'][1]],dyaw)
                place(by(lab),[rx+d[0],ry+d[1],rz+(o[2]-s0['loc'][2])])
            report['entry']=dict(camera=[cx,cy,cz],yaw=cam_yaw,pitch=cam_pitch,deck_yaw=yaw_d,deck_pitch=pit_d,sign_root=[rx,ry,rz],sign_yaw=new_syaw)
            # Deck selection volume now spans the visible deck so the distant deck stays aimable.
            dt=P['deck_target'];dk=by('IA_Hill_Deck_Select');place(dk,dt['center'])
            bc=dk.get_component_by_class(unreal.BoxComponent);bc.modify();bc.set_box_extent(V(dt['extent']))
            # 5. Deck: 170cm visitor (eye 158cm), telescope moved away from the stairs.
            slow.enter_progress_frame(1,'Deck view and telescope spacing')
            K=P['deck'];floor=3517.56
            t0=orig['HILL_TELESCOPE_PLACED']['loc'];dtx,dty=K['telescope_xy'][0]-t0[0],K['telescope_xy'][1]-t0[1]
            place(by('HILL_TELESCOPE_PLACED'),[t0[0]+dtx,t0[1]+dty,t0[2]])
            for lab in ('FC_Hill_Telescope_Fill','ANCHOR_Hill_SkyView'):
                o=orig[lab]['loc'];place(by(lab),[o[0]+dtx,o[1]+dty,o[2]])
            deck=by('ANCHOR_Hill_Deck');place(deck,[K['camera'][0],K['camera'][1],floor+K['eye_height']],(K['pitch'],K['yaw'],0))
            deck.get_component_by_class(unreal.CameraComponent).set_field_of_view(K['fov'])
            # 3. Stair LED strips under every nosing (from the deck mesh tread analysis) + soft fills.
            slow.enter_progress_frame(1,'Stair lights')
            # (label, axis, edge, z_tread, span_from, span_to): axis 'x' = descending +X, 'y' = descending +Y
            treads=[('00','x',867.0,3517.6,4573,4645),('01','x',882.0,3507.6,4573,4645),('02','x',897.0,3497.5,4573,4645),
                    ('03','x',933.0,3487.4,4573,4645),('04','y',4645.0,3477.3,897,969),('05','y',4661.0,3467.2,897,969),
                    ('06','y',4676.0,3457.0,897,969),('07','y',4691.0,3447.0,897,969)]
            for n,ax,edge,z,a0,a1 in treads:
                length=(a1-a0)-4;mid=(a0+a1)/2
                if ax=='x':box('SM_FC_Hill_StairLED_'+n,[edge+.7,mid,z-1.6],[1.2,length,1.4],0,led)
                else:box('SM_FC_Hill_StairLED_'+n,[mid,edge+.7,z-1.6],[length,1.2,1.4],0,led)
            point('L_FC_Hill_Stair_Upper',[884,4609,3532],70,170)
            point('L_FC_Hill_Stair_Landing',[935,4612,3505],60,160)
            point('L_FC_Hill_Stair_Lower',[933,4672,3482],60,160)
            # 4. EXIT wood sign on the deck railing beside the stair opening (top rail 3577.6, segment x~852, y 4645-4689).
            slow.enter_progress_frame(1,'EXIT wood sign')
            sx,sy,sz=848.5,4667.0,3566.5
            box('SM_FC_Hill_Exit_Board',[sx,sy,sz],[2.0,40.0,13.0],0,boardm)
            box('SM_FC_Hill_Exit_Underline',[sx-1.15,sy,sz-3.6],[.3,22.0,.5],0,line)
            # EXIT lettering built from thin emissive strokes (crisp at night, no font atlas).
            for a in [a for a in actors() if a.get_actor_label()=='TXT_FC_Hill_Exit']:AS.destroy_actor(a)
            fx=sx-1.15;H_,W_,St=6.0,3.8,.75;y=sy-8.1;zc=sz+.9;strokes=[]
            def st(n,y0,z0,y1,z1):
                cy_,cz_=(y0+y1)/2,(z0+z1)/2;L_=math.hypot(y1-y0,z1-z0)+St;ang=math.degrees(math.atan2(z1-z0,y1-y0))
                a=box('SM_FC_Hill_Exit_'+n,[fx,cy_,cz_],[.3,L_,St],0,line);a.set_actor_rotation(R(0,0,-ang),False)
            b,t_=zc-H_/2,zc+H_/2
            st('E1',y,b,y,t_);st('E2',y,t_,y+W_,t_);st('E3',y,zc,y+W_*.8,zc);st('E4',y,b,y+W_,b);y+=W_+1.4
            st('X1',y,b,y+W_,t_);st('X2',y,t_,y+W_,b);y+=W_+1.4
            st('I1',y+St/2,b,y+St/2,t_);y+=St+1.4
            st('T1',y,t_,y+W_,t_);st('T2',y+W_/2,b,y+W_/2,t_)
            point('L_FC_Hill_Exit_Sign',[820,4667,3585],25,90,(1,.8,.6))
            slow.enter_progress_frame(1,'Save')
            assert not slow.should_cancel(),'cancelled'
    if APPLY:
        report['saved']=bool(unreal.EditorLevelLibrary.save_current_level());assert report['saved']
except Exception:
    report['errors'].append(traceback.format_exc());unreal.log_error(report['errors'][-1])
finally:
    REPORT.write_text(json.dumps(report,indent=1,ensure_ascii=False))
    unreal.log('HILL_UI_APPLY_DONE errors=%d'%len(report['errors']))
    unreal.SystemLibrary.quit_editor()
