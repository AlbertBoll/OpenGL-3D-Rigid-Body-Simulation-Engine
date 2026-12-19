'use strict';
const get = id => document.getElementById(id);
const state = { group: 'bookmarks', index: 0, mode: 'wipe', source: 'NVIDIA reference' };
const base = '../../../logs/pre_editor/bistro-night/';
const png = (run, key) => base + run + '/' + key + '.png';
const result = key => png('reviewFrames', key);
const cycles = key => ['Cycles', png('referenceFull', key)];
const orca = 'file:///C:/dev/GEngineAssetLibrary/References/Bistro/Bistro_Night.png';
const number = n => String(n).padStart(2, '0');
const notes = [
  ['cafe','Café exterior','Compare the glow at the balcony, the hanging bulbs, the sign and the scooter shadow. The reference and the reconstructed camera differ slightly.'],
  ['frontage','At street level','Follow the light from the bulbs across the entrance and the curved curb.'],
  ['masonry','Upper masonry','Watch the relief in the brick courses, shaded upper floors and balcony railings. The curtains and glazing keep their original materials.'],
  ['arch','The arch','Compare light on the near walls with the darker passage and the pools of light beyond.'],
  ['street','Side street','Inspect the lamp spacing, the cobblestone response and the transition into shadow.'],
  ['terrace','Across the terrace','Check the reflected light under the canopy and the wood and ironwork between the tables.'],
  ['glazing','Café windows','Compare the positions of the reflected fixtures, the window dirt and the softer reflections behind the glass. The Window track collection moves through this pose.'],
  ['scooter','Scooter','Inspect the tire contacts, stand and changes in highlight width across paint and chrome.'],
  ['gateway','Gateway','Compare the paving at the entrance with the recessed walls and distant lights.'],
  ['lane','Far lane','A more distant part of the exterior tests how well the same exposure works away from the café.'],
  ['courtyard','Courtyard','Check shadows from the fixtures and the transition between building fronts.'],
  ['roof','Above the terrace','This elevated view shows the brackets, awnings, street lamps and the strings from the other side.'],
  ['flowers','Planters','Inspect the leaves, cutout edges and the shaded surfaces behind the planters.'],
  ['paving','Oblique paving','Look across the street at a shallow angle to inspect texture detail and the direction of light.'],
  ['stones','Cobblestones','Check the rough highlights and mortar joints at close range. The source mesh has no individual displaced stones.'],
  ['canopy','Under the awning','Check the underside, the recessed menu lamps and the shape of bright reflections in the panes.'],
  ['facade','Apartments','Compare the depth of the masonry and the varied illumination of the windows across the street.'],
  ['arcade','Inside the arcade','Trace shadows around the supports and inspect the tonal range from the passage to the open street.'],
  ['metal','Paint and chrome','The scooter shows a wide range of surface roughness. Watch the painted wheel guard and chrome trim.'],
  ['bookshop','Bookshop sign','Follow the light from the patterned sign onto the nearby surfaces. Its visible color changes with viewing angle and occlusion.'],
  ['pharmacy','Pharmacy sign','This fixture is well away from the café. The same lighting calculation, lens response and exposure apply here.']
];
const bookmarks = notes.map(([key, name, detail]) => ({
  key, name, detail, right: result(key), linear: key,
  sources: [...(key === 'cafe' ? [['NVIDIA reference', orca]] : []), cycles(key),
            ...(['bookshop','pharmacy'].includes(key) ? [] : [['Earlier bake', png('momentsF', key)]])]
}));
const track = Array.from({length:17}, (_,i) => {
  const key = 'pan' + number(i);
  const linear = i % 4 === 0 ? (i === 8 ? 'glazing' : key) : null;
  const cm = (i - 8) * 2.25;
  return {key, name: (cm > 0 ? '+' : '') + cm + ' cm', right: result(key), linear,
    detail:'The camera moves sideways in 2.25 cm steps at fixed orientation. Five positions include an independent path trace.',
    sources:linear ? [cycles(linear)] : []};
});
const anchors = ['show','step1','step2','step3','step4','terrace','walk','upper','left','right','ground','reverse','across','return'];
const legacy = ['Showcase','Step 1','Step 2','Step 3','Step 4','Terrace','Walk','Upper floors','Look left','Look right','Ground','Reverse','Across','Return'].map((name,i) => {
  const key = 'legacy' + anchors[i];
  return {key, name, detail:'Night lighting at a camera position from the earlier daytime regression route. The position, orientation and field of view are preserved. Exposure stays at +8 EV.',
          right:result(key), sources:[]};
});
const study = (name,detail,a,b,key,l,r,after=key,slug=key) => ({key:slug,name,detail,right:png(b,after),tag:r,sources:[[l,png(a,key)]]});
const studies = [
  study('Diffuse interreflection','Early layout. The left image excludes bounced light. Compare the shadow sides of furniture, the canopy and the building recesses.',
        'trialDirect','viewC','terrace','Direct only','With indirect light'),
  study('Reflection geometry','Early layout. The directional field alone cannot place the off-screen lamps accurately in these panes.',
        'trialBroad','viewC','glazing','Broad field','With ray queries'),
  study('Normal mapping','A flat normal control compared with the authored normal maps. Inspect cobbles and wall relief.',
        'flatD','viewD','cafe','Flat normals','Source normals'),
  study('Fixture registration','The camera is fixed. The foreground strings were aligned to the supplied frame with whole-instance transforms and five existing material slots. These are pilot solves.',
        'viewC','viewD','match','Source placements','Reconstructed strings','cafe'),
  study('Angular response','Both pilots keep the measured flux. The second also uses the measured direction of a partially visible emitter where the shift is resolvable.',
        'capD','momentsF','metal','Centered apertures','Measured directions'),
  study('Rough reflections','Pilot comparison of two ways to sample reflected light. Bright lamps can break into separate highlights with a finite set of rays.',
        'momentsF','raysG','canopy','Mirror direction','28 directions per pixel'),
  study('Lamp reflections','These pilot images both use 12 directions per pixel. The area integral on the right avoids estimating a tiny bright source with a sparse set of rays. Look at the reflected bulbs.',
        'raysK','raysH','canopy','Sampled lamp','Integrated lamp','canopy','aperture'),
  study('Smooth glass','The left pilot models every reflection as a rough lobe. On the right a perfectly smooth pane uses a traced mirror direction. Compare the street lamp shape through the window frame.',
        'bothN','deltaP','canopy','Finite lobe','Mirror limit','canopy','glass'),
  study('Chrome highlights','Look at the rack behind the seat and the trim above the wheel. The right pilot accounts for the range of smooth normals within a sample. Both use the same underlying material.',
        'horizonM','bothN','metal','Single normal','Filtered normals','metal','chrome'),
  study('Pharmacy LEDs','The full-pixel texture footprint at every MSAA sample smears the luminous pattern. The right pilot matches the footprint to each sample. Inspect the lights at native resolution.',
        'trialU','stratumV','pharmacy','Full pixel','Per sample','pharmacy','leds'),
  study('Sign color','The same original sign lights both scenes. The right image uses the texture color visible to each surface. Inspect the tint on the awning above the books.',
        'signsF','colorsG','bookshop0','Average color','Visible color','bookshop'),
  study('Contact detail','Compare the earlier solve with the review result. The latter includes finer contacts, more source samples and six diffuse passes. This comparison changes multiple inputs.',
        'momentsF','reviewFrames','scooter','Earlier bake','Review result'),
  study('Editing a fixture','Both images show an unlit working draft after a placement change. The correction keeps the diagnostic at 0 EV and leaves authored camera settings intact.',
        'editSavedA','editSavedB','back','Earlier draft','Neutral preview')
];
const sets={bookmarks,track,legacy,studies};
const current=()=>sets[state.group][state.index];
const indicate=()=>{
  const range=get('wipe');
  get('stage').style.setProperty('--reveal',(range.value/10)+'%');
  range.setAttribute('aria-valuetext',(range.value/10)+'% reference');
};
const updateMode=()=>{
  const mode=current().sources.length ? state.mode : 'single';
  get('stage').className=mode;
  get('modes').hidden=!current().sources.length;
  get('sources').hidden=!current().sources.length;
  for(const b of get('modes').children)b.setAttribute('aria-pressed',String(b.dataset.mode===mode));
  get('hint').textContent=mode==='wipe'?'Drag the divider. Use ← and → to change views.':'Use ← and → to change views. Press F for full screen.';
};
function setSource(){
  const row=current();
  const choice=row.sources.find(([key])=>key===get('compare').value);
  if(!choice){
    get('source').hidden=true;
    get('left').removeAttribute('src');
    return;
  }
  const [label,file]=choice;
  get('left').src=get('source').href=file;
  get('source').hidden=false;
  get('source').textContent=label+' PNG ↗';
  get('left').alt=label+' · '+row.name;
  get('tagLeft').textContent=label;
  if(label==='Earlier bake')get('detail').textContent='The earlier three-pass bake uses the same fixture layout and exposure. The review includes finer contacts, denser sampling and a smoother roll-off for bright highlights. This comparison changes several inputs.';
  else get('detail').textContent=row.detail;
}
function show(index, reveal=true){
  const items=sets[state.group];
  state.index=(index+items.length)%items.length;
  const row=current();
  get('failed').hidden=true;
  get('name').textContent=(state.group==='track'?'Window track · ':'')+row.name;
  get('detail').textContent=row.detail;
  get('ordinal').textContent=number(state.index+1)+' / '+number(items.length);
  get('tier').textContent=state.group==='studies' ? (row.key==='back'?'Unlit draft':'Pilot comparison') : 'High Fidelity';
  get('tagRight').textContent=row.tag||'GEngine';
  get('right').alt='GEngine · '+row.name;
  get('right').src=get('engine').href=row.right;
  get('engine').textContent=(row.tag||'GEngine')+' PNG ↗';
  get('linear').hidden=!row.linear;
  if(row.linear)get('linear').href=base+'cyclesD/'+row.linear+'.exr';
  get('compare').replaceChildren(...row.sources.map(([item])=>new Option(item,item)));
  if(row.sources.some(([item])=>item===state.source))get('compare').value=state.source;
  else if(state.group==='bookmarks' && row.key==='cafe')get('compare').value='NVIDIA reference';
  setSource();
  updateMode();
  get('track').hidden=state.group!=='track';
  if(state.group==='track'){
    get('scrub').value=state.index;
    get('cm').value=row.name;
  }
  const rail=get('rail');
  Array.from(rail.children).forEach((item,i)=>item.setAttribute('aria-current',String(i===state.index)));
  if(reveal){
    const item=rail.children[state.index];
    if(item.offsetTop<rail.scrollTop+rail.offsetTop || item.offsetTop+item.offsetHeight>rail.scrollTop+rail.offsetTop+rail.clientHeight)
      rail.scrollTop=item.offsetTop-rail.offsetTop-(rail.clientHeight-item.offsetHeight)/2;
    if(item.offsetLeft<rail.scrollLeft+rail.offsetLeft || item.offsetLeft+item.offsetWidth>rail.scrollLeft+rail.offsetLeft+rail.clientWidth)
      rail.scrollLeft=item.offsetLeft-rail.offsetLeft-(rail.clientWidth-item.offsetWidth)/2;
  }
  history.replaceState(null,'',location.href.split('#')[0]+'#'+state.group+'-'+row.key);
}
function collection(group,index=0){
  state.group=group;
  get('group').value=group;
  const cards=sets[group].map((row,i)=>{
    const button=document.createElement('button');
    const img=document.createElement('img');
    img.alt=''; img.loading='lazy'; img.src=row.right.replace('.png','-small.png');
    const title=document.createElement('span'), num=document.createElement('small');
    num.textContent=number(i+1);
    title.append(num,document.createTextNode(row.name));
    button.append(img,title);
    button.onclick=()=>show(i,false);
    return button;
  });
  get('rail').replaceChildren(...cards);
  show(index);
}
get('right').onerror=get('left').onerror=()=>{get('failed').hidden=false;};
get('wipe').oninput=indicate;
get('scrub').oninput=()=>show(Number(get('scrub').value));
get('group').onchange=e=>collection(e.target.value);
get('prev').onclick=()=>show(state.index-1);
get('next').onclick=()=>show(state.index+1);
get('compare').onchange=e=>{
  state.source=e.target.value;
  if(state.mode==='single')state.mode='wipe';
  get('failed').hidden=true;
  setSource();
  updateMode();
};
for(const b of get('modes').children)b.onclick=()=>{state.mode=b.dataset.mode;updateMode();};
async function full(){
  if(document.fullscreenElement)await document.exitFullscreen();
  else await get('display').requestFullscreen();
}
get('full').hidden=!document.fullscreenEnabled;
get('full').onclick=full;
document.addEventListener('keydown',e=>{
  if(e.ctrlKey||e.metaKey||e.altKey||e.target.matches('select'))return;
  if(e.key.toLowerCase()==='f' && document.fullscreenEnabled){full();return;}
  if(e.target.matches('input'))return;
  if(e.key==='ArrowRight'||e.key==='ArrowLeft'){
    e.preventDefault();
    show(state.index+(e.key==='ArrowRight'?1:-1));
  }
});
get('wipe').addEventListener('pointerup',e=>e.target.blur());
const [group,key]=location.hash.slice(1).split('-');
indicate();
if(Object.hasOwn(sets,group))collection(group,Math.max(0,sets[group].findIndex(row=>row.key===key)));
else collection('bookmarks');
