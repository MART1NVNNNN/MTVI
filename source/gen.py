# makes mtvi_rows.h: the panel's rows, texts (vi, en) and what each one is wired to. Only wired rows get in.
import json
d=json.load(open('rows.json')); P=d['PAGES']; INFO=d['INFO']; OPT=d['OPT']
F=lambda var,**k:dict(g=f'C.{var}',s=f'C.{var} = v',**k)
I=lambda var,**k:dict(g=f'C.{var}',s=f'C.{var} = (int)(v + 0.5f)',**k)
G=lambda var,ini,**k:dict(g=f'{var}',s=f'{var} = (int)(v + 0.5f); ini_wi("{ini}", {var})',**k)
A=lambda act,**k:dict(a=act,**k)
T=[r for r in P[10]['rows']]
def add(at,k,name,help,info,opts,oi):
    P[10]['rows'].insert(at,dict(k=k,type='c',name=name,help=help,opts=opts)); INFO[k]=info
    for i,x in enumerate(oi): OPT[k+str(i)]=x
add(1,'ulay',['Kiểu bảng','Panel shape'],['Dọc thì gọn một bên, ngang thì rộng hơn','Tall sits at the side, wide shows more'],['Bảng dọc nằm gọn một bên màn hình, vẫn nhìn thấy đường. Bảng ngang rộng hơn, có hình vô lăng.','The tall panel stays at one side so you still see the road. The wide one is bigger and shows the wheel.'],[['Ngang','Wide'],['Dọc','Tall']],[['Bảng ngang, có hình vô lăng bên phải.','Wide panel with the wheel on the right.'],['Bảng dọc, gọn một bên màn hình.','Tall panel at one side of the screen.']])
add(2,'usize',['Cỡ bảng','Panel size'],['Hoặc bấm phím - và +, hoặc kéo góc dưới phải','Or press - and +, or drag the lower right corner'],['Bảng dọc và bảng ngang nhớ cỡ riêng. Muốn cỡ lẻ thì kéo góc dưới phải của bảng, hoặc bấm phím - và +.','The tall and the wide panel remember their own size. For sizes in between, drag the lower right corner or press - and +.'],[['Nhỏ','Small'],['Vừa','Medium'],['Lớn','Large'],['Hết cỡ','Full']],[])
add(3,'upos',['Chỗ đặt bảng','Panel position'],['Hoặc nắm chữ MTVI kéo đi đâu cũng được','Or drag the MTVI name anywhere'],['Đặt bảng bên trái, giữa hay bên phải. Muốn chỗ khác thì nắm chữ MTVI ở góc trên mà kéo.','Left, middle or right. For anywhere else, drag the MTVI name at the top.'],[['Trái','Left'],['Giữa','Middle'],['Phải','Right']],[])
add2=lambda pg,at,k,ty,name,help,info,**kw:(P[pg]['rows'].insert(at,dict(k=k,type=ty,name=name,help=help,**kw)),INFO.__setitem__(k,info))
add2(8,0,'dash','t',['Đồng hồ đẹp','Speedometer'],['Thay cho số, tốc độ và vòng tua dạng chữ','Replaces the plain gear, speed and rev text'],['Mặt đồng hồ bằng hình của Wheel Bridge, thêm được mặt mới tải về.','Picture gauges from Wheel Bridge; downloaded skins work too.'])
for r in P[8]['rows']:
    if r['k']=='skin': r.clear(); r.update(k='skin',type='a',name=['Mặt đồng hồ','Gauge skin'],help=['Bấm để đổi mặt khác','Press for the next one'],btn=['Đổi','Next']); INFO['skin']=['Tải thêm mặt mới thì giải nén vào thư mục skins của MTVI, rồi bấm ở đây là thấy.','Unzip more skins into the MTVI skins folder and they show up here.']
add2(6,1,'rhold','s',['Giữ phanh bao lâu thì lùi','Hold the brake to reverse'],['Tính từ lúc xe đã dừng hẳn. 0,2 là như MT6 cũ','Counted once stopped. 0.2 is how old MT6 was'],['Đạp phanh là xe đứng yên, giữ đủ số giây này mới lùi, lùi từ từ. Chờ đèn đỏ thì bấm phanh tay. Chế độ Tự động D/R không bao giờ lùi bằng phanh.','The brake holds the car; keep it down this long and it reverses gently. Waiting at a light? Tap the handbrake. Auto D/R never reverses on the brake.'],min=0.2,max=5,step=0.1,unit=' s',v=2)
add2(6,2,'hbt','t',['Bấm một cái là giữ phanh tay','Tap to hold the handbrake'],['Bấm lần nữa mới nhả','Tap again to let go'],['Bấm nhanh thì phanh tay giữ luôn, đèn (P) đỏ trên đồng hồ sáng. Đè nút thì nhả tay là hết, để drift.','A quick tap keeps it on and the red (P) lamp lights on the gauge. Held down it works while you hold it, for drifting.'])
add2(6,1,'drd','a',['Nút vào số D','D button'],['Cho chế độ Tự động D/R','For Auto D/R'],['Bấm ô này rồi bấm nút trên vô lăng. Trùng nút phanh tay cũng được: đang ở D thì nút đó vẫn là phanh tay.','Click, then press a rim button. It may share the handbrake button: in D that button is still the handbrake.'],btn=['Chưa gán','Not set'])
add2(6,2,'drr','a',['Nút vào số R','R button'],['Cho chế độ Tự động D/R','For Auto D/R'],['Bấm ô này rồi bấm nút trên vô lăng. Dừng hẳn, đạp phanh, bấm nút này là vào R.','Click, then press a rim button. Stop, foot on the brake, press it for R.'],btn=['Chưa gán','Not set'])
add2(6,3,'drn','a',['Nút vào số N (số mo)','N button'],['Hoặc bấm nút D và R cùng lúc','Or press D and R together'],['Về N thì máy không đẩy xe nữa. Đường dốc xe vẫn tuột, nên giữ phanh.','In N the engine no longer pushes. On a slope the car still rolls, so keep the brake on.'],btn=['Chưa gán','Not set'])
add2(6,4,'drp','a',['Nút vào số P (đậu xe)','P button'],['Hoặc giữ nút D và R cùng lúc một giây','Or hold D and R together for a second'],['Khoá xe đứng yên, đạp ga cũng không chạy. Muốn đi thì đạp phanh rồi vào D hoặc R.','Locks the car; the gas does nothing. To go: brake on, then D or R.'],btn=['Chưa gán','Not set'])
add2(6,5,'ah','c',['Auto Hold','Auto Hold'],['Nhả chân phanh xe vẫn đứng yên, nhấp ga là đi','The car stays put off the brake until you touch the gas'],['Giữ xe đứng yên khi bạn nhả chân phanh, màn hình hiện chữ HOLD. Nhấp ga là đi.','Holds the car when you lift off the brake; the screen says HOLD. Touch the gas to go.'],opts=[['Tắt','Off'],['Đạp sâu','Deep press'],['Luôn giữ','Every stop']])
add2(6,6,'drh','a',['Nút bật tắt Auto Hold','Auto Hold button'],['Bật tắt ngay lúc đang lái','Switch it while driving'],['Bấm một cái là tắt, bấm nữa là bật lại.','One press off, the next on again.'],btn=['Chưa gán','Not set'])
OPT['ah0']=['Đạp phanh thường: nhả ra là xe trôi.','The car creeps whenever you lift.']; OPT['ah1']=['Dừng rồi đạp sâu thêm một cái là giữ. Đạp thường thì xe vẫn trôi.','Once stopped, one deep press holds it. A normal press still creeps.']; OPT['ah2']=['Cứ dừng hẳn là giữ, không trôi cho tới khi bạn nhấp ga.','Every full stop holds; no creep until the gas.']
for r in P[6]['rows']:
    if r['k']=='creep': r['help']=['Tự động, Tự động D/R và Bán tự động','Auto, Auto D/R and Semi-auto']; INFO['creep']=['Nhả phanh tới đâu xe trôi tới đó, ở R thì trôi lùi. Đạp phanh, phanh tay hoặc về N là đứng yên. Kéo về 0 là tắt.','Ease off the brake and the car creeps, backwards in R. Brake, handbrake or N hold it. 0 turns it off.']
B={
'drd':A('dr_ask(1)'),'drr':A('dr_ask(2)'),'drn':A('dr_ask(3)'),'drp':A('dr_ask(4)'),'drh':A('dr_ask(5)'),'ah':dict(g='g_ah',s='ah_set((int)(v + 0.5f))'),
'rhold':dict(g='g_rev_hold',s='g_rev_hold = v; ini_wf("rev_hold", v)'),'hbt':G('g_hb_tog','hb_toggle'),
'dash':dict(g='g_dash',s='g_dash = v > 0.5f'),'skin':A('skin_next(1)'),'edit':A('hud_edit_open()'),'radar':dict(g='g_hw[HW_RADAR]',s='g_hw[HW_RADAR] = v > 0.5f'),'drift':dict(g='g_hw[HW_DRIFT]',s='g_hw[HW_DRIFT] = v > 0.5f'),'gm':dict(g='g_hw[HW_GM]',s='g_hw[HW_GM] = v > 0.5f'),'graph':dict(g='g_hw[HW_GRAPH]',s='g_hw[HW_GRAPH] = v > 0.5f'),'tyre':dict(g='g_hw[HW_TYRE]',s='g_hw[HW_TYRE] = v > 0.5f'),
'op':dict(g='g_dop',s='g_dop = (int)(v + 0.5f)'),'fp':dict(g='g_dash_fp',s='g_dash_fp = v > 0.5f'),'sla':dict(g='g_sla',s='g_sla = (int)(v + 0.5f)'),
'led':dict(g='g_led_on',s='g_led_on = v > 0.5f'),'x0_8':dict(g='g_led_proto',s='g_led_proto = (int)(v + 0.5f)'),'x0_9':dict(g='g_led_from',s='g_led_from = (int)(v + 0.5f)'),'x0_10':dict(g='g_led_full',s='g_led_full = (int)(v + 0.5f)'),'x0_11':dict(g='g_led_flash',s='g_led_flash = v > 0.5f'),
'stop':F('x_stop'),'damp':F('x_damp'),'air':F('x_air'),'csp':F('x_csp'),'x3_1':F('x_vib'),'x3_9':F('x_lock'),'awd':F('x_awd'),
'roll':G('g_roll','hill_roll'),'creep':dict(g='g_creep',s='g_creep = v; ini_wf("idle_creep", v)'),
'snd':dict(g='g_snd',s='g_snd = v; if (v > 0) snd_play(WAV_SHIFT, sizeof WAV_SHIFT, v)'),'beep':dict(g='g_beep',s='g_beep = v > 0.5f'),'grind':dict(g='g_grind',s='g_grind = v > 0.5f'),
'b3':A('ui_test_open()'),'c3':A('report_zip()'),
'ulay':dict(g='ui_tall',s='ui_tall = v > 0.5f'),'usize':dict(g='ui_size_get()',s='ui_size_set((int)(v + 0.5f))'),
'upos':dict(g='ui_fx[ui_tall] < 0.25f ? 0 : ui_fx[ui_tall] > 0.75f ? 2 : 1',s='ui_fx[ui_tall] = v < 0.5f ? 0.015f : v < 1.5f ? 0.5f : 0.985f'),
# port
'pauto':dict(g='g_port_ini == 0',s='g_port_ini = v > 0.5f ? 0 : g_port + 1; ini_wi("port", g_port_ini); port_apply()'),
'pcam':dict(g='GA_VK[GA_CAMERA] == VK_F6 ? 0 : GA_VK[GA_CAMERA] == VK_F7 ? 1 : 2',s='if (v < 1.5f) { GA_VK[GA_CAMERA] = v < 0.5f ? VK_F6 : VK_F7; ini_wi("camera_key", GA_VK[GA_CAMERA]); } else ui_key_wait = 2'),
'pvp':dict(g='g_nopad ? 2 : !g_xi_hooked ? 2 : g_vpad_always ? 0 : 1',s='g_vpad_mode = (int)v; ini_wi("vpad_mode", g_vpad_mode); ui_say(L("Tắt game mở lại để đổi tay cầm ảo.", "Restart the game to change the virtual controller."))'),
'pmute':G('g_pad_mute','pad_mute'),
'pkeys':A('ui_keys_check()'),'pwiz':A('ui_wizard_open()'),
# wheel
'model':dict(g='g_wmodel',s='wheel_model_set(g_wbrand, (int)v)'),
'drive':dict(g='g_wdrive',s='g_wdrive = (int)v; ini_wi("wheel_drive", g_wdrive); C.ffb_min = g_wdrive == 0 ? 0.08f : g_wdrive == 1 ? 0.04f : 0.0f'),
'range':I('wheel_range'),'wz':A('a_wizard(0)'),'inv':I('ffb_invert'),
'minf':dict(g='C.ffb_min * 100',s='C.ffb_min = v / 100'),
'x0_0':I('probe'),'x0_3':A('C.use_clutch_pedal = 1; a_cal(WZ_CLU)'),'x0_5':F('v3_maxnm'),'x0_7':F('pedal_adz'),
# steering
'path':dict(g='g_steer_write ? 0 : 1',s='g_steer_write = v < 0.5f; ini_wi("steer_write", g_steer_write); g_chan_steer_on = 1; ini_wi("chan_steer", 1)'),
'keep':F('steer_keep'),'boost':F('st_boost'),'soft':F('st_soft'),'cs':G('g_no_assist','no_game_assist'),'hs2':F('st_fast',mx=1),
'dz':dict(g='C.st_dz * 100',s='C.st_dz = v / 100'),'x1_0':F('st_fast_at'),'x1_1':I('soft_lock'),
'x1_2':G('g_chan_on','veh_chan'),'x1_3':G('g_chan_ped','chan_pedals'),
# force
'tune':A('tune_start()'),'gain':F('ffb_gain'),'heft':F('heft'),'calm':F('calm'),'kerb':F('kerb_feel'),'surf':F('surf_feel'),'wet':F('wet_feel'),
'shift':F('shift_kick'),'hum':F('hum'),'spin':F('spin_feel'),'x2_1':F('v3_latacc'),'x2_2':F('slip_opt'),'x2_4':F('sat_gamma',mn=0.3,mx=1),
# force details
'sat':F('v3_sat'),'stand':F('v3_scrub_brk',mx=5),'rack':F('v3_rack_nm'),'thump':F('thump'),'rear':F('rear_feel'),'crest':F('crest'),
'absp':F('ffb_abs'),'hit':F('v3_coll'),'clip':I('soft_clip'),'x3_0':F('v3_nl_mid'),'x3_2':F('v3_loose_sat'),'x3_3':F('v3_surface'),
'x3_4':F('v3_scrub_k'),'x3_6':F('v3_scrub_zero'),'x3_7':F('v3_visc_max',mn=0,mx=2,st=0.05),'x3_8':F('damp_min'),'x3_11':F('ffb_mech'),
# car feel
'preset':dict(g='g_preset',s='preset_set((int)v)'),'percar':G('g_percar','percar'),'weight':F('v3_nl_low'),'ratio':F('st_ratio'),
'cyl':dict(g='C.cyl_f',s='C.cyl_f = v'),'grip':dict(g='1 - C.post_min',s='C.post_min = C.v3_us_min = 1 - v'),'x4_2':F('park_load'),
# gears
'gear':dict(g='drive_get()',s='drive_set((int)(v + 0.5f))',
   opts=[['Tự động','Auto'],['Tự động D/R','Auto D/R'],['Bán tự động','Semi-auto'],['Số sàn','Manual'],['Của game','Game']],
   oi={0:['Máy tự sang số. Nhả phanh là xe trôi nhẹ, giữ phanh lâu mới lùi.','Shifts by itself. Creeps off the brake; hold the brake down a while to reverse.'],
   1:['Như xe thật: một nút vào D, một nút vào R, cả hai là N. Phải dừng hẳn và đạp phanh mới đổi được. Phanh không bao giờ làm xe lùi.','Like a real car: one button for D, one for R, both for N. Only when stopped with the brake on. The brake never reverses.'],
   2:['Lên số bằng lẫy, xe chậm lại thì tự về số thấp. Không cần côn.','Shift up with the paddle; it drops gears itself as you slow. No clutch.'],
   3:['Tự lên xuống số bằng lẫy hoặc cần số.','You shift every gear with the paddles or a shifter.'],4:['Để hộp số gốc của game, MTVI không sang số.','The game’s own gearbox, MTVI does not shift.']}),
'pergear':G('g_pergear','pergear'),'stall':I('stall_on'),'bite':F('clutch_point'),'hs':I('hshifter'),'abs':I('abs_on'),'tcs':I('tcs_on'),
'lc':I('lc_on'),'sl':I('sl_on'),'blip':I('dn_blip'),'cut':I('up_cut'),'dnl':F('overrev'),
'brv':dict(g='!C.rev_ikt',s='C.rev_ikt = v < 0.5f'),
'x5_0':F('up_lo'),'x5_1':F('up_hi'),'x5_2':F('dn_lo'),'x5_3':F('dn_hi'),'x5_4':I('shift_delay_ms'),'x5_5':F('abs_slip'),
'x5_6':F('tcs_min',mn=1,mx=2,st=0.01,unit=''),'x5_7':F('tcs_max',mn=1,mx=3,st=0.01,unit=''),'x5_8':F('lc_rpm'),'x5_9':I('cc_on'),'x5_10':F('sl_speed'),
# camera
'fov':dict(g='g_fov[3]',s='s_fov(v, 3)',mn=0,help=['Trong xe, góc thứ nhất. 0 là theo game','In the car, first person. 0 leaves it to the game']),
'cab':I('cabin_wheel'),'x6_0':dict(g='g_fov[0]',s='s_fov(v, 0)'),'x6_1':dict(g='g_fov[1]',s='s_fov(v, 1)'),'x6_2':dict(g='g_fov[2]',s='s_fov(v, 2)'),
'x6_3':I('auto_lookback'),'x6_4':G('g_dpad_look','dpad_look'),
# hud
'pedal':dict(g='C.hud_wheel',s='C.hud_wheel = C.hud_ped = v > 0.5f'),'mph':dict(g='C.hud_speed == 2',s='C.hud_speed = v > 0.5f ? 2 : 1'),
'x7_0':I('hud_gear'),'x7_1':I('hud_mode'),'x7_2':I('hud_rpm'),'x7_3':dict(g='C.rpm_red * 100',s='C.rpm_red = v / 100'),'x7_4':I('hud_ind'),'x7_5':I('wheel_degs'),'x7_6':I('wheel_mark'),'x7_10':A('a_hud_reset(0)'),
# buttons
'b1':A('ui_binds_open(0)'),'b2':A('ui_binds_open(1)'),'b4':A('ui_cal_pedals()'),'auto':I('auto_src'),
'x8_0':G('g_ind_ms[0]','ind_tap_tp'),'x8_1':G('g_ind_ms[1]','ind_tap_fp'),'x8_4':I('src_notify'),
# tools
'key':A('ui_key_wait = 1'),'c1':A('code_copy()'),'c2':A('code_paste()'),'cr':A('ui_about()'),'rec':A('a_rec(0)'),
'x9_0':I('log'),'x9_2':A('a_loadfind(0)'),'x9_3':A('a_siren_off(0)'),'x9_5':I('enabled'),
}
fix={'key':(['Bấm vào ô rồi bấm phím mới. Trùng phím thì bảng báo ngay','Click, then press a new key. You are told if it is taken'],['Mặc định là End, vì các phím F đã bị Kerosene và bản port dùng hết.','End by default, because Kerosene and the ports already use the F keys.']),
 'led':None,
 'b1':(['Lên số, xuống số, đổi hộp số','Shift up, shift down, gearbox mode'],['Chọn chức năng rồi bấm nút vô lăng muốn dùng.','Pick a function, then press the rim button you want.']),
 'b2':(['Còi, đèn, xi nhan, điện thoại, góc nhìn','Horn, lights, indicators, phone, camera'],['Chọn chức năng rồi bấm nút vô lăng muốn dùng.','Pick a function, then press the rim button you want.']),
 'c2':(['Dán rồi, không ưng thì bấm Hoàn tác','Do not like it? Press Undo'],None),
 'x3_7':(None,['Xoay càng nhanh càng cản. Giúp thả tay ra vô lăng về êm.','More drag the faster you turn. Smooths the return.'])}

# ---- 0.9.86
H=lambda k,h,inf=None,name=None:[(r.__setitem__('help',h),INFO.__setitem__(k,inf or INFO[k]),r.__setitem__('name',name or r['name'])) for p in P for r in p['rows'] if r['k']==k]
H('sh',['Kéo lên thấy nắp ca-pô','Up shows the bonnet']); H('trk',['Cần webcam hoặc máy theo dõi đầu, mở opentrack','Needs a webcam or tracker with opentrack'])
H('cam',['Đổi góc nhìn là trả lại camera của game','Changing the view hands it back to the game'],['Đặt mắt đúng chỗ người lái, có đầu nhúc nhích theo xe. Bật ở đây hoặc gán nút trong mục Nút. Mở điện thoại hay ngắm bắn thì tự trả về game.','Puts your eyes where the driver’s are, with head movement. Switch it here or with a rim button. The phone and aiming use the game’s view.'])
H('hb',['Bấm rồi kéo cần phanh tay hết cỡ','Click, then pull the lever all the way'],['Cho cần phanh tay USB cắm rời. Kéo quá một phần ba là ăn phanh tay.','For a separate USB handbrake. Past a third of its travel the handbrake is on.'])
for r in P[6]['rows']:
    if r['k']=='hb': r.update(type='a',btn=['Nhận','Detect'])
    if r['k']=='eng': r['help']=['Gán nút Nổ máy trong mục Nút trước đã','Map the Engine button under Buttons first']
    if r['k']=='clu': r['help']=['Cho chế độ Số sàn và bàn đạp côn','For Manual with a clutch pedal']
for r in P[10]['rows']:
    if r['k']=='note': r['help']=['Tắt để quay video cho sạch','Turn off for clean video']
add2(8,3,'lamp','t',['Dải đèn báo','Lamp strip'],['Xi nhan, đèn cốt, đèn pha, phanh tay','Indicators, low and high beam, handbrake'],['Đèn báo riêng một dải, dùng khi mặt đồng hồ không có đèn. Vẫn dời và đổi cỡ được.','A strip of its own, for gauge skins without lamps. Move and size it like the rest.'])
add2(8,4,'engg','t',['Ô thông số máy','Engine block'],['Nhiệt máy, mô men, turbo, nitro, xăng','Heat, torque, boost, nitro, fuel'],['Đọc thẳng từ động cơ trong game, xe không có turbo hay nitro thì ô đó mờ đi.','Read from the engine in the game. What the car lacks stays dim.'])
add2(8,5,'tripg','t',['Đồng hồ hành trình','Trip computer'],['Số km, tốc độ trung bình, mức ăn xăng','Distance, average speed, fuel use'],['Gán nút Đồng hồ hành trình về 0 trong mục Nút để tính lại từ đầu.','Map Trip back to 0 under Buttons to start again.'])
add2(8,6,'dynog','t',['Biểu đồ dyno','Dyno sheet'],['Đạp hết ga một số, đường công suất tự hiện','Full throttle through a gear draws the curve'],['Biết xe khoẻ nhất ở vòng tua nào để sang số cho đúng lúc.','Shows where the car pulls hardest, so you know when to shift.'])
add2(8,9,'indsnd','s',['Tiếng tách xi nhan','Indicator ticks'],['Kéo về 0 là tắt','0 turns it off'],['Tiếng tách theo nhịp đèn xi nhan trên đồng hồ.','A tick in time with the lamp on the gauge.'],min=0,max=1,step=0.05)
add2(8,10,'turbo','s',['Tiếng xả turbo','Turbo blow-off'],['Chỉ xe có turbo thật mới kêu','Only on cars that have a turbo'],['Nhả ga khi turbo đang căng thì nghe tiếng xì.','Lift off with the boost up and you hear it go.'],min=0,max=1,step=0.05)
add2(4,5,'dmg','s',['Xe móp thì lái lệch','Damage feel'],['Đụng mạnh là vô lăng kéo về bên bị móp, sửa xe là hết','A hard hit makes the rim pull until you repair'],['Nổ lốp trước cũng kéo lệch và rung theo bánh. Kéo về 0 là tắt.','A burst front tyre pulls too and shakes with the wheel. 0 is off.'],min=0,max=1,step=0.05)
add2(7,1,'cfov',  's',['Góc rộng camera ghế lái','Driver camera width'],['Cao thì thấy rộng hơn','Higher shows more'],['Chỉ cho camera ghế lái của MTVI, không đổi camera của game.','Only for the MTVI driver camera.'],min=30,max=110,step=1,unit='°')
add2(7,2,'film','c',['Góc quay phim','Filming view'],['Có nút Góc quay phim kế tiếp trong mục Nút','A rim button for the next view is under Buttons'],['Tám góc trong xe để quay clip: ghế phụ, qua vai, tay lái, mặt người lái, cần số, bàn đạp, ghế sau, đồng hồ.','Eight places inside the car for clips.'],opts=[['Tắt','Off'],['Phụ','Seat'],['Vai','Shldr'],['Tay','Hands'],['Mặt','Face']])
add2(7,3,'film2','c',['Góc quay phim khác','More filming views'],['','' ],['Cần số, bàn đạp, ghế sau, đồng hồ trên táp lô.','Gear stick, pedals, rear seat, dashboard.'],opts=[['Tắt','Off'],['Cần số','Stick'],['Bàn đạp','Pedals'],['Ghế sau','Rear'],['Táp lô','Dash']])
add2(7,4,'fcut','s',['Tự đổi góc quay sau','Cut by itself after'],['0 là đứng yên một góc','0 stays on one view'],['Đang quay phim thì cứ bấy nhiêu giây là nhảy sang góc kế.','While filming, it moves to the next view after this long.'],min=0,max=30,step=1,unit=' s')
add2(7,5,'fhud','t',['Giấu đồng hồ khi quay phim','Hide gauges while filming'],['Cho hình sạch','For a clean picture'],['Chỉ giấu đồng hồ của MTVI.','Hides the MTVI gauges only.'])
add2(9,2,'cfn','a',['Đèn, cửa, cốp, kính, nổ máy','Lights, doors, windows, engine'],['Cả nút camera MTVI và nháy pha','Also the MTVI camera and flash'],['Đèn pha, nháy pha, đèn khẩn cấp, cửa, nắp máy, cốp, kính, nổ máy, camera.','High beam, flash, hazards, doors, bonnet, boot, windows, engine, camera.'],btn=['Mở','Open'])
add2(10,6,'simhub','t',['Gửi dữ liệu cho SimHub','Send data to SimHub'],['Trong SimHub chọn Forza Horizon 5, cổng 5300','In SimHub pick Forza Horizon 5, port 5300'],['Cho màn hình phụ, đèn, máy rung dùng SimHub. Chỉ gửi trong máy này.','For dash screens, lights and shakers run by SimHub. Stays on this PC.'])
W=lambda var,**k:dict(g=var,s=var+' = v',**k)
T_=lambda var:dict(g=var,s=var+' = v > 0.5f')
B.update({'csa':W('g_csa'),'mass':W('g_rackw'),'x3_10':W('g_tyd'),'dmg':W('g_dmg'),'eb':W('g_ebr'),'hill':W('g_hill'),'clu':T_('g_cshift'),'hb':A('g_hbx_cal = 1; ui_say(L("Kéo cần phanh tay hết cỡ trong 10 giây.", "Pull the handbrake all the way within 10 seconds."))'),'shock':W('g_shock'),'eng':T_('g_engkey'),'x5_11':W('g_clt'),'x5_12':W('g_cli'),
'cam':dict(g='g_cam_on',s='g_cam_on = v > 0.5f; if (g_cam_on) g_rec_view = 0'),'sh':W('g_cs_h'),'sf':W('g_cs_f'),'ss':W('g_cs_s'),'dn':W('g_cs_dn'),'look':W('g_c_look'),'sl2':W('g_c_slide'),'g':W('g_c_g'),'lim':W('g_c_lim'),'rs':W('g_c_ret'),'hh':T_('g_c_hh'),'hd':T_('g_c_hd'),'x6_5':W('g_c_glide'),
'trk':T_('g_t_on'),'x6_6':W('g_t_turn'),'x6_7':W('g_t_lean'),'x6_8':W('g_t_smooth'),'x6_9':dict(g='g_t_inv',s='g_t_inv = v > 0.5f'),'cfov':W('g_c_fov'),'film':dict(g='g_rec_view > 4 ? 0 : g_rec_view',s='g_rec_view = (int)(v + 0.5f)'),'film2':dict(g='g_rec_view > 4 ? g_rec_view - 4 : 0',s='g_rec_view = v < 0.5f ? 0 : (int)(v + 4.5f)'),'fcut':dict(g='g_rec_cut',s='g_rec_cut = (int)(v + 0.5f)'),'fhud':T_('g_rec_hud'),
'lamp':T_('g_hw[HW_LAMP]'),'engg':T_('g_hw[HW_ENG]'),'tripg':T_('g_hw[HW_TRIP]'),'dynog':T_('g_hw[HW_DYNO]'),'indsnd':W('g_ind_snd'),'turbo':W('g_turbo'),'dim':T_('g_hud_dim'),'phone':T_('g_hud_phone'),'x7_7':T_('g_hud_pause'),
'x8_2':T_('g_indswap'),'cfn':A('ui_binds_open(2)'),'note':T_('g_note'),'simhub':T_('g_simhub')})
for r in P[7]['rows']:
    if r['k']=='x6_9': r.update(type='t',name=['Theo đầu: đảo chiều','Tracking: invert'],help=['Quay trái mà hình qua phải thì bật','If you turn left and the view goes right']); INFO['x6_9']=['opentrack gửi về cổng 4242 (UDP over network). Đổi cổng trong mt6.ini, dòng track_port.','opentrack sends to port 4242 (UDP over network). Another port: track_port in mt6.ini.']

for r in P[1]['rows']:
    if r['k']=='x0_8': r.update(name=['Loại đèn vô lăng MOZA','MOZA light type'],help=['Cứ để Tự lo là được','Leave it on Auto'],opts=[['Tự lo','Auto'],['Vô lăng ES','ES rim'],['Đời mới','Newer']]); INFO['x0_8']=['Vô lăng ES đi kèm R3 và R5 nghe lệnh khác các vô lăng đời mới. Tự lo thì gửi cả hai.','The ES rim that comes with the R3 and R5 takes another command than newer rims. Auto sends both.']; OPT.update({'x0_80':['Gửi cả hai kiểu, vô lăng nào cũng sáng.','Sends both, works on any rim.'],'x0_81':['Vô lăng đi kèm R3, R5.','The rim bundled with the R3 and R5.'],'x0_82':['Vô lăng mua rời đời mới.','Newer rims sold on their own.']})
ix=[i for i,r in enumerate(P[1]['rows']) if r['k']=='led']
LP=[(pi,i) for pi,p in enumerate(P) for i,r in enumerate(p['rows']) if r['k']=='led'][0]
add2(LP[0],LP[1]+1,'ledt','a',['Thử đèn vòng tua','Test the rev lights'],['Đèn chạy qua lại rồi chớp, không cần nổ máy','Runs up and down, then flashes. No engine needed'],['Tắt MOZA Pit House trước, vì nó giữ cổng của vô lăng. Bấm thử cũng chỉnh đèn vô lăng về kiểu chạy theo vòng tua.','Close MOZA Pit House first, it holds the port. The test also sets the rim’s lights to follow the revs.'],btn=['Thử','Test'])
B['ledt']=A('led_test(); ui_say(g_led_state == -1 ? L("Cổng đang bận. Tắt MOZA Pit House rồi thử lại.", "The port is busy. Close MOZA Pit House and try again.") : L("Nhìn đèn trên vô lăng trong 4 giây.", "Watch the rim for 4 seconds."))')
HP=[(pi,i) for pi,p in enumerate(P) for i,r in enumerate(p['rows']) if r['k']=='hbt'][0]
add2(HP[0],HP[1]+1,'hbg','t',['Đạp ga thì tự nhả phanh tay','Gas releases the handbrake'],['Tắt thì chỉ bấm nút lần nữa mới nhả','Off: only the button releases it'],['Như xe có phanh tay điện tử thì bật. Tắt thì phanh tay giữ nguyên, kể cả khi đạp ga hay xuống xe rồi lên lại.','On works like an electronic parking brake. Off keeps it on through gas, and when you get out and back in.'])
B['hbg']=dict(g='g_hb_gas',s='g_hb_gas = v > 0.5f')
SK=[i for i,r in enumerate(P[8]['rows']) if r['k']=='skin'][0]
add2(8,SK+1,'neon','a',['Đồng hồ neon: kiểu','Neon gauge: shape'],['Bấm để bật, bấm tiếp để đổi 5 kiểu','Press to use it, again for the next of 5 shapes'],['Có xăng, nhiệt độ máy, thân xe, nitro và đèn báo phanh tay, lốp xẹp. Muốn về mặt cũ thì bấm ở dòng Mặt đồng hồ.','Shows fuel, engine heat, body, nitro, handbrake and flat tyre. Use the Gauge skin row to go back.'],btn=['Bật','Use'])
add2(8,SK+2,'neonc','a',['Đồng hồ neon: màu','Neon gauge: colour'],['Bấm để đổi màu, có 7 màu','Press for the next of 7 colours'],['Tím, xanh dương, xanh ngọc, xanh lá, đỏ, cam, hồng.','Purple, blue, cyan, green, red, orange, pink.'],btn=['Bật','Use'])
add2(8,SK+3,'dsz','s',['Cỡ mặt đồng hồ','Gauge size'],['Kéo để phóng to hay thu nhỏ','Drag to make it bigger or smaller'],['Dùng cho mọi mặt đồng hồ, 100% là cỡ gốc. Muốn dời chỗ thì bấm Kéo thả vị trí.','For every gauge skin, 100% is the original size. To move it, use Drag into place.'],min=40,max=230,step=5,unit='%')
add2(8,SK+4,'dbg','s',['Nền đen sau đồng hồ neon','Dark patch behind the neon gauge'],['0 là trong suốt, kéo lên thì nền đậm dần','0 is see-through, drag up for a darker patch'],['Trong suốt thì chữ và vạch có viền tối mỏng để vẫn đọc được trên nền sáng. Các mặt đồng hồ hình có nền riêng nên không đổi theo dòng này.','Without the patch, text and lines get a thin dark edge so they still read on a bright road. Picture skins have a background of their own and do not follow this row.'],min=0,max=100,step=5,unit='%')
B['dbg']=dict(g='g_dash_bg',s='g_dash_bg = (int)(v + 0.5f)')
B['neon']=A('neon_next(false)'); B['neonc']=A('neon_next(true)'); B['dsz']=dict(g='hw_s[0] / 0.26f * 100',s='hw_s[0] = clampf(v * 0.0026f, 0.1f, 0.6f)')
HR=[i for i,r in enumerate(P[6]['rows']) if r['k']=='hbt'][0]
add2(6,HR+1,'hbr','t',['Kéo phanh tay vẫn rồ ga được','Gas against the handbrake'],['Bánh quay, máy lên vòng mà xe đứng yên','Wheels turn and revs rise while the car stays'],['Chỉ khi xe đang đứng. Nhả phanh tay là xe vọt đi. Tắt thì như game gốc: kéo phanh tay là ga không ăn.','Only at a standstill. Let the handbrake go and the car launches. Off is the stock game: no gas with the handbrake on.'])
EK=[i for i,r in enumerate(P[6]['rows']) if r['k']=='eng'][0]
add2(6,EK,'engb','a',['Nút đề máy, tắt máy','Start and stop button'],['Bấm ô này rồi bấm nút trên vô lăng','Click, then press a rim button'],['Một nút cho cả hai: máy đang tắt thì đề, đang nổ thì tắt.','One button for both: it starts a stopped engine and stops a running one.'],btn=['Chưa gán','Not set'])
B['hbr']=dict(g='g_hbr',s='g_hbr = v > 0.5f'); B['engb']=A('dr_ask(CF_ENGINE + 10)')
for r in P[6]['rows']:
    if r['k']=='eng': r['name']=['Lên xe phải đề máy','Start the car yourself']; r['help']=['Cần gán nút đề máy ở dòng trên','Needs the start button in the row above']; INFO['eng']=['Lên xe thì máy tắt sẵn, đạp ga không chạy cho tới khi bấm nút đề. Xe đang nổ máy thì giữ nguyên. Chưa gán nút thì máy tự nổ như game gốc.','The car waits with its engine off until you press the button. One that is already running stays on. Without a button it starts by itself, as in the stock game.']
SL=[i for i,r in enumerate(P[8]['rows']) if r['k']=='sla'][0]
add2(8,SL,'slaa','t',['Đèn sang số học theo xe','Shift light learns each car'],['Đạp hết ga vài lần là nó biết lúc nào nên lên số','A few full-throttle pulls and it knows the best moment'],['Tính từ lực kéo thật của máy và tỉ số từng số. Chưa học xong thì dùng mức cố định ở dòng dưới. Đèn vòng tua trên vô lăng cũng theo.','Worked out from the engine\'s real torque and the gear ratios. Until then the fixed value below is used. The rim lights follow it too.'])
B['slaa']=dict(g='g_sla_auto',s='g_sla_auto = v > 0.5f')
for r in sum((p['rows'] for p in P),[]):
    if 'g_turbo' in str(B.get(r['k'],'')): r['name']=['Tiếng turbo','Turbo sound']; INFO[r['k']]=['Chỉ xe có turbo mới kêu: hú theo hơi ép và vòng tua, nhả ga thì xì.','Only cars with a turbo: it whistles with the boost and revs, and sighs when you lift.']; r['help']=['Tiếng hú khi ép hơi và tiếng xả khi nhả ga','The whistle on boost and the blow-off when you lift']
P[6]['rows']=[r for r in P[6]['rows'] if r['k']!='eng']
B.pop('eng')
for r in P[6]['rows']:
    if r['k']=='engb': r['help']=['Đạp ga hoặc phanh cũng nổ máy','The gas or the brake starts it too']
INFO['engb']=['Lên xe là máy luôn tắt. Đạp ga, giữ phanh một chút hoặc bấm nút này thì máy nổ, rồi xe mới chạy. Đang nổ mà bấm là tắt máy.','The engine is always off when you get in. Press the gas, hold the brake a moment or press this button and it starts; only then the car moves. Pressed again it stops the engine.']
CB=[i for i,r in enumerate(P[7]['rows']) if r['k']=='cab'][0]
add2(7,0,'gfp','t',['Góc nhìn thứ nhất của game','The game’s first person'],['Hết bị sáng quá khi chạy nhanh','No more over-bright view at speed'],['Khi bật Camera ghế lái thì MTVI gọi góc nhìn thứ nhất có sẵn của game thay cho camera riêng, nên ánh sáng luôn đúng. Chỉnh ghế, độ rộng và đầu lắc chỉ dùng cho camera riêng của MTVI. Xe nào game không cho thì MTVI tự dùng camera riêng.','With the driver camera on, MTVI asks for the game’s own first person instead of its own camera, so the light stays right. Seat, width and head movement belong to MTVI’s camera only. Where the game refuses, MTVI’s camera is used.'])
add2(7,CB+2,'hands','t',['Tay cầm vô lăng','Hands on the wheel'],['Tay tài xế xoay theo vô lăng của bạn','The driver’s hands turn with your rim'],['Chỉ ở góc nhìn thứ nhất. Đánh lái nhiều thì từng tay buông ra rồi nắm lại, sang số thì với cần số hoặc bấm lẫy. Lần đầu lên mỗi xe chờ vài giây cho nó nhận xe. Từ Wheel Bridge của mrmJin, còn thử nghiệm.','In first person only. On big turns one hand at a time lets go and takes hold again; for a shift one goes to the stick or pulls a paddle. The first time in each car it needs a few seconds. From Wheel Bridge by mrmJin, experimental.'])
add2(7,CB+3,'feet','t',['Chân đạp bàn đạp','Feet on the pedals'],['Chân đạp theo ga, phanh, côn của bạn','They work your gas, brake and clutch'],['Chỉ ở góc nhìn thứ nhất, nhìn xuống là thấy.','In first person, look down to see them.'])
add2(7,CB+4,'hlet','s',['Tay buông vô lăng ở','Hands let go at'],['Đánh lái quá góc này thì đổi tay','Past this turn a hand moves'],['Nhỏ thì đổi tay sớm, lớn thì tay giữ lâu hơn.','Lower lets go sooner, higher holds on longer.'],min=40,max=90,step=5,unit='°')
add2(7,CB+5,'hrim','s',['Tay: cỡ vành vô lăng','Hands: rim size'],['Tay chui vào trong hay hở ra thì kéo','If they sit inside or outside the rim'],['Nhớ riêng cho từng xe.','Kept for each car.'],min=-5,max=5,step=.5,unit=' cm')
add2(7,CB+6,'hdep','s',['Tay: gần hay xa bạn','Hands: toward you'],['Tay nằm sau hay trước vành thì kéo','If they sit behind or in front of the rim'],['Nhớ riêng cho từng xe.','Kept for each car.'],min=-8,max=8,step=.5,unit=' cm')
add2(7,CB+7,'seatc','t',['Nhớ ghế theo từng xe','Seat kept for each car'],['Chỉnh ghế xe nào thì xe đó nhớ','Each car keeps the seat you set'],['Gồm ghế cao thấp, tới lui, trái phải, nhìn chúi và chỗ đặt tay.','Height, forward, side, tilt and where the hands sit.'])
add2(7,CB+8,'lang','s',['Liếc trái phải bằng D-pad','Look around with the D-pad'],['Cho camera ghế lái của MTVI. 0 là tắt','For MTVI’s driver camera. 0 is off'],['Giữ trái hoặc phải để liếc sang, nhả ra thì đầu quay về.','Hold left or right to look there; let go and the head turns back.'],min=0,max=120,step=5,unit='°')
B.update(gfp=T_('g_hd_gfp'),hands=T_('g_hd_on'),feet=T_('g_hd_feet'),stick=T_('g_hd_stick'),hlet=W('g_hd_let'),hrim=W('g_hd_rim'),hdep=W('g_hd_dep'),seatc=T_('g_seatcar'),lang=W('g_c_lang'))
# built-in values, shown on the slider and in the note; what depends on the wheel is worked out in ui_def()
DF=dict(slaa=1,hbg=0,hbr=1,dsz=100,dbg=0,x0_7=.25,x0_8=0,x0_9=30,x0_10=92,x0_11=1,keep=.25,boost=0,soft=0,cs=1,csa=0,hs2=0,dz=0,stop=1,x1_0=80,x1_1=720,gain=100,heft=1,calm=1,kerb=1,surf=1,wet=1,shift=.3,hum=0,spin=.4,x2_1=12,x2_2=5.5,x2_4=1,
 sat=1.7,stand=1.9,damp=1,rack=.2,mass=0,dmg=0,thump=1,rear=.4,crest=1,air=0,absp=.6,hit=1,csp=0,clip=1,x3_0=1,x3_1=30,x3_2=1,x3_3=1,x3_4=1,x3_6=2,x3_7=.1,x3_8=40,x3_9=0,x3_10=0,x3_11=.6,weight=.7,awd=0,ratio=1,cyl=6,grip=.6,x4_2=.25,
 ah=1,rhold=2,hbt=1,roll=0,creep=.8,eb=0,hill=0,clu=0,bite=.5,shock=0,dnl=1.15,brv=1,x5_0=.6,x5_1=.92,x5_2=.3,x5_3=.55,x5_4=600,x5_5=.8,x5_6=1.2,x5_7=1.4,x5_8=.625,x5_10=130,x5_11=1,x5_12=0,
 cam=0,gfp=0,hands=0,feet=0,stick=0,hlet=65,hrim=0,hdep=0,seatc=1,lang=70,cfov=60,fcut=0,fhud=1,fov=0,sh=0,sf=0,look=.4,g=.5,cab=1,trk=0,ss=0,dn=0,sl2=.8,lim=20,rs=1,hh=1,hd=0,x6_0=0,x6_1=0,x6_2=0,x6_4=1,x6_5=.4,x6_6=1,x6_7=1,x6_8=.1,x6_9=0,
 dash=1,indsnd=0,turbo=0,op=95,fp=0,sla=92,dim=0,phone=1,x7_3=85,x7_7=1,x8_0=90,x8_1=90,x8_2=0,simhub=0,snd=0,beep=0,grind=1,note=1)
q=lambda s:'"'+s.replace('\\','\\\\').replace('"','\\"')+'"'
rows=[];miss=set(B)
get=[];st=[];act=[];opts=[]
for pi,p in enumerate(P):
    for r in p['rows']:
        k=r['k']
        if k not in B: continue
        miss.discard(k); b=B[k]; h=b.get('help') or r['help']; inf=INFO[k]
        if fix.get(k): h=fix[k][0] or h; inf=fix[k][1] or inf
        o=b.get('opts') or r.get('opts') or []; oid=-1
        if r['type']=='c':
            oid=len(opts); oi=[]
            for i in range(len(o)):
                x=(b.get('oi') or {}).get(i) or OPT.get(k+str(i)) or ['','']; oi.append(x)
            opts.append((o,oi))
        ident='R_'+k; n=len(rows)
        rows.append(f'  {{{q(k)}, {pi}, {dict(s="RT_SLIDER",t="RT_TOGGLE",c="RT_CHOICE",a="RT_ACTION")[r["type"]]}, {int(bool(r.get("adv")))}, {{{q(r["name"][0])}, {q(r["name"][1])}}}, {{{q(h[0])}, {q(h[1])}}}, {{{q(inf[0])}, {q(inf[1])}}}, {float(b.get("mn",r.get("min") or 0))}f, {float(b.get("mx",r.get("max") or 1))}f, {float(b.get("st",r.get("step") or 1))}f, {q(b.get("unit",r.get("unit") or ""))}, {oid}, {len(o)}, {{{q((r.get("btn") or ["",""])[0])}, {q((r.get("btn") or ["",""])[1])}}}}},')
        if 'a' in b: act.append(f'  case {n}: {b["a"]}; break;')
        else: get.append(f'  case {n}: return (float)({b["g"]});'); st.append(f'  case {n}: {b["s"]}; break;')
assert not miss,miss
out='// generated by gen.py from the approved panel design\nenum { RT_SLIDER, RT_TOGGLE, RT_CHOICE, RT_ACTION };\ntypedef struct { const char *key; u8 page, type, adv; const char *n[2], *h[2], *i[2]; float mn, mx, st; const char *unit; int opt, nopt; const char *btn[2]; } UiRow;\n'
out+='static const UiRow UR[] = {\n'+'\n'.join(rows)+'\n};\n#define UR_N ((int)(sizeof UR / sizeof *UR))\n'
out+='typedef struct { const char *n[2], *i[2]; } UiOpt;\nstatic const UiOpt UO[][6] = {\n'
for o,oi in opts: out+='  {'+', '.join(f'{{{{{q(a[0])}, {q(a[1])}}}, {{{q(x[0])}, {q(x[1])}}}}}' for a,x in zip(o,oi))+('' if o else '{{0}}')+'},\n'
out+='};\nstatic const char *UP[][2] = {\n'+'\n'.join(f'  {{{q(p["name"][0])}, {q(p["name"][1])}}},' for p in P)+'\n};\n#define UP_N ((int)(sizeof UP / sizeof *UP))\n'
out+='static float ur_get(int id) { switch (id) {\n'+'\n'.join(get)+'\n  } return 0; }\nstatic void ur_set(int id, float v) { switch (id) {\n'+'\n'.join(st)+'\n  } }\nstatic void ur_act(int id) { switch (id) {\n'+'\n'.join(act)+'\n  } }\n'
keys=[r['k'] for p in P for r in p['rows'] if r['k'] in B]; assert not set(DF)-set(keys),set(DF)-set(keys)
print('sliders without a fixed default:',[r['k'] for p in P for r in p['rows'] if r['k'] in B and r['type']=='s' and r['k'] not in DF])
out+='static const float UD[UR_N] = {'+', '.join(f'{float(DF[k])}f' if k in DF else 'NAN' for k in keys)+'};\n'
open('mtvi_rows.h','w').write(out); print(len(rows),'rows',{p['name'][1]:sum(1 for r in p['rows'] if r['k'] in B) for p in P})
