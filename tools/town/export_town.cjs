// Headless export of the browser game's Chapmanville (town builder run in msedge) to glTF + gameplay-data JSON.
const { chromium }=require(process.env.PW),path=require('path'),fs=require('fs');
const S=process.env.S, OUT=process.env.OUT;
(async()=>{const b=await chromium.launch({channel:'msedge',headless:true,args:['--enable-unsafe-webgpu','--enable-gpu','--disable-background-timer-throttling']});
try{const p=await b.newPage({viewport:{width:1280,height:720}});p.on('pageerror',e=>console.log('ERR',e.message.slice(0,350)));p.on('console',m=>{const t=m.text();if(t.startsWith('EXP'))console.log(t.slice(0,500))});
await p.route('**/*',r=>{let u=new URL(r.request().url());if(u.hostname!=='game.local')return r.abort();
 if(u.pathname==='/__exporter.js')return r.fulfill({path:S+'/exporter.js'});
 let f=path.resolve('.'+decodeURIComponent(u.pathname));return f.startsWith(process.cwd()+path.sep)&&fs.existsSync(f)?r.fulfill({path:f}):r.fulfill({status:404,body:''})});
await p.goto('https://game.local/woods.html?nointro');await p.waitForFunction(()=>window.__app?.GAME,null,{timeout:180000});await p.waitForTimeout(1500);
await p.addScriptTag({url:'https://game.local/__exporter.js'});
const res=await p.evaluate(async()=>{
 const A=__app,T=A.THREE;if(!A.TOWN.g)A.townBuild();const TOWN=A.TOWN,g=TOWN.g;
 const log=(...a)=>console.log('EXP',...a);
 // ---- gameplay data (local coordinates: world minus TOWN.ox/oz and townBase)
 const base=g.position.y,ox=TOWN.ox,oz=TOWN.oz;
 const L=(x,y,z)=>[+(x-ox).toFixed(4),+(y-base).toFixed(4),+(z-oz).toFixed(4)];
 const plain=o=>{const r={};for(const k in o){const v=o[k];if(typeof v==='number'||typeof v==='string'||typeof v==='boolean')r[k]=v;else if(Array.isArray(v)&&v.every(e=>typeof e==='number'||typeof e==='string'))r[k]=v;}return r;};
 const data={origin:{ox,oz,base},
  doors:TOWN.doors.map(d=>({...plain(d),local:L(d.x,d.y,d.z)})),
  chalks:TOWN.chalks.map(d=>({...plain(d),local:L(d.x,d.y,d.z)})),
  bells:TOWN.bells.map(b=>[+(b[0]-ox).toFixed(3),+(b[1]-oz).toFixed(3)]),
  lamps:TOWN.lamps.map(v=>L(v.x,v.y,v.z)),
  solids:TOWN.solids.map(s=>[...s.map(x=>+x.toFixed(3))].map((x,i)=>i===0||i===2?+(x-ox).toFixed(3):i===1||i===3?+(x-oz).toFixed(3):x)),
  fire:TOWN.fire?[TOWN.fire[0]-ox,TOWN.fire[1]-oz]:null,
  crates:(TOWN.crates||[]).map(c=>c.group?c.group.position.toArray():null),
  interiors:(TOWN.interiors||[]).map(i=>({...plain(i),roomKeys:i.room?Object.keys(i.room):null,room:i.room&&i.room.length?i.room:undefined,lights:(i.lights||[]).map(v=>v.toArray?v.toArray():v)})),
  portals:(A.FORT.portals||[]).filter(q=>q.town).map(q=>({...plain(q),local:L(q.x,q.y,q.z)})),
 };
 g.position.set(0,0,0);g.updateMatrixWorld(true);
 // ---- compressed (KTX2) textures cannot be exported: draw them to a canvas on the GPU
 const R=A.renderer; const canvasOf=new Map();
 async function transcode(tex){
   if(canvasOf.has(tex.source))return canvasOf.get(tex.source);
   const w=tex.image.width,h=tex.image.height;
   const rt=new T.RenderTarget(w,h,{type:T.UnsignedByteType,format:T.RGBAFormat,depthBuffer:false});rt.texture.colorSpace=T.SRGBColorSpace;
   const sc=new T.Scene(),cam=new T.OrthographicCamera(-1,1,1,-1,0,1);
   const qm=new T.MeshBasicNodeMaterial({map:tex,transparent:true,depthTest:false,depthWrite:false});
   sc.add(new T.Mesh(new T.PlaneGeometry(2,2),qm));
   const old=R.getRenderTarget();R.setRenderTarget(rt);R.setClearColor(0x000000,0);R.clear();R.render(sc,cam);await new Promise(r=>setTimeout(r,150));R.clear();R.render(sc,cam);R.setRenderTarget(old);
   const px=await R.readRenderTargetPixelsAsync(rt,0,0,w,h);
   const c=document.createElement('canvas');c.width=w;c.height=h;const ctx=c.getContext('2d');const id=ctx.createImageData(w,h);id.data.set(new Uint8ClampedArray(px.buffer,px.byteOffset,w*h*4));
   const tmp=document.createElement('canvas');tmp.width=w;tmp.height=h;tmp.getContext('2d').putImageData(id,0,0);ctx.drawImage(tmp,0,0);canvasOf.set(tex.source,c);return c;
 }
 const texCache=new Map();
 async function fixTex(t,tag,opaque){ if(!t)return null; const ck=t.source.uuid+'|'+t.colorSpace; if(texCache.has(ck))return texCache.get(ck);
   let out;
   if(t.isCompressedTexture){ const c=await transcode(t); out=new T.CanvasTexture(c); out.flipY=false; log('transcoded',tag,t.image.width,t.image.height); }
   else { out=t.clone(); out.needsUpdate=true; }
   out.colorSpace=t.colorSpace; out.name=tag; out.wrapS=out.wrapT=T.RepeatWrapping; out.repeat.set(1,1); out.offset.set(0,0); out.rotation=0; out.channel=0;
   if(opaque&&!(t.image instanceof HTMLCanvasElement))out.userData.mimeType='image/jpeg';
   texCache.set(ck,out);return out; }
 const repOf=(m)=>{const t=m.map||m.normalMap||m.roughnessMap||m.emissiveMap;return t?[t.repeat.x,t.repeat.y,t.offset.x,t.offset.y]:[1,1,0,0];};
 const mats=new Map();
 async function conv(m){ if(mats.has(m))return mats.get(m);
   const mname='M'+String(mats.size).padStart(2,'0')+'_'+((m.name||m.type.replace('Material','').replace('Node','')).replace(/[^A-Za-z0-9]+/g,'_'))+(m.colorNode?'_proc':'');
   const n=new T.MeshStandardMaterial({name:mname,color:m.color?m.color.clone():new T.Color(0xffffff),map:await fixTex(m.map,(m.name||'mat')+'_c',!m.alphaTest&&!m.transparent),normalMap:await fixTex(m.normalMap,(m.name||'mat')+'_n',true),
     roughnessMap:await fixTex(m.roughnessMap,(m.name||'mat')+'_orm',true),aoMap:await fixTex(m.aoMap,(m.name||'mat')+'_orm',true),
     roughness:m.roughness??0.85,metalness:m.metalness??0,side:m.side,transparent:!!m.transparent,opacity:m.opacity??1,alphaTest:m.alphaTest||0,vertexColors:!!m.vertexColors});
   if(n.roughnessMap){n.roughness=1;} if(n.map&&m.isMeshBasicMaterial){}
   if(m.emissive&&m.emissive.getHex()){n.emissive.copy(m.emissive);n.emissiveMap=await fixTex(m.emissiveMap,'em');n.emissiveIntensity=m.emissiveIntensity??1;}
   if(m.isMeshBasicMaterial){n.emissive.copy(m.color);n.emissiveMap=n.map;n.color.set(0);n.roughness=1;}
   n.userData={src:m.type,rep:repOf(m)};
   mats.set(m,n);return n;}
 const geos=new Map();
 function cleanGeo(geo,rep){ const key=geo.uuid+'|'+rep.join(','); if(geos.has(key))return geos.get(key);
   const ng=new T.BufferGeometry(); for(const k of ['position','normal','uv','color']){ const at=geo.attributes[k]; if(!at)continue;
     if(k==='uv'&&(rep[0]!==1||rep[1]!==1||rep[2]||rep[3])){ const u=at.clone(); for(let i=0;i<u.count;i++)u.setXY(i,u.getX(i)*rep[0]+rep[2],u.getY(i)*rep[1]+rep[3]); ng.setAttribute(k,u);} else ng.setAttribute(k,at); }
   if(geo.index)ng.setIndex(geo.index); geos.set(key,ng); return ng;}
 const stats={skipped:[],expanded:[],kept:0};
 const meshes=[];g.traverse(o=>{if(o.isMesh)meshes.push(o)});
 for(const o of meshes){
  const label=o.name||(o.parent===g?'#'+g.children.indexOf(o):'');
  const parent=o.parent;
  const rm=(why)=>{stats.skipped.push(label+':'+why);parent.remove(o);};
  if(!o.layers.isEnabled(0)){rm('shadowclone');continue;}
  if(o===TOWN.river){rm('river (the valley has its own)');continue;}
  if(o.name==='Campfire smoke'||o.name==='Lamplight'||o.userData?.veg){rm('fx');continue;}
  const attrs=Object.keys(o.geometry.attributes);
  if(attrs.includes('aSplat')){ // the town's ground: keep the flat basin, drop the surrounding hills (the valley landscape provides those)
    const ge=o.geometry,P=ge.attributes.position,N=ge.attributes.normal,U=ge.attributes.uv,C=ge.attributes.aSplat,ix=ge.index;   // COLOR_0 carries the splat weights (road, mud, shade/1.2) the ground material blends by
    const X0=-98,X1=98,Z0=-48,Z1=66,sm=(a,b,x)=>{const t=Math.min(1,Math.max(0,(x-a)/(b-a)));return t*t*(3-2*t)};
    const outP=[],outN=[],outU=[],outC=[];const tri=ix?ix.count/3:P.count/3;let kept=0;
    for(let t=0;t<tri;t++){const v=[0,1,2].map(k=>ix?ix.getX(t*3+k):t*3+k);
      if(!v.every(i=>{const x=P.getX(i),z=P.getZ(i);return x>=X0&&x<=X1&&z>=Z0&&z<=Z1}))continue; kept++;
      for(const i of v){const x=P.getX(i),y=P.getY(i),z=P.getZ(i);const w=y>0?(1-sm(55,98,Math.abs(x)))*(1-sm(38,66,z)):1-sm(-38,-48,z)*0+0;
        outP.push(x,y*w,z);outN.push(N.getX(i),N.getY(i),N.getZ(i));outU.push(U.getX(i),U.getY(i));if(C)outC.push(C.getX(i),C.getY(i),Math.min(1,C.getZ(i)/1.2));}}
    const ng=new T.BufferGeometry();ng.setAttribute('position',new T.Float32BufferAttribute(outP,3));ng.setAttribute('normal',new T.Float32BufferAttribute(outN,3));ng.setAttribute('uv',new T.Float32BufferAttribute(outU,2));if(C)ng.setAttribute('color',new T.Float32BufferAttribute(outC,3));
    const m0=await conv(o.material);o.geometry=ng;o.material=m0;o.name='ground';stats.kept++;log('ground tris',kept,'of',tri);continue;}
  if(attrs.includes('aCard')||attrs.includes('aTile')||attrs.includes('aBase')){rm('groundcover');continue;}
  if(Array.isArray(o.material)){rm('multimat');continue;}
  const mat=await conv(o.material), rep=o.material.map||o.material.normalMap?repOf(o.material):[1,1,0,0];
  if(!o.geometry.attributes.uv)rep.splice(0,4,1,1,0,0);
  const geo=cleanGeo(o.geometry,rep);
  if(o.isInstancedMesh){
    const n=o.instanceMatrix.count; if(n>60){rm('instances'+n);continue;}
    const grp=new T.Group();grp.name=(o.material.name||o.name||'inst')+'_x'+n;grp.matrix.copy(o.matrix);grp.matrixAutoUpdate=false;
    const im=new T.Matrix4();
    for(let i=0;i<n;i++){o.getMatrixAt(i,im);const c=new T.Mesh(geo,mat);c.name=grp.name+'_'+i;c.matrixAutoUpdate=false;c.matrix.copy(im);grp.add(c);}
    parent.add(grp);parent.remove(o);stats.expanded.push(grp.name);continue;
  }
  o.geometry=geo;o.material=mat;stats.kept++;
 }
 // drop non-mesh helper content (lights, sprites) and empty groups
 const junk=[];g.traverse(o=>{if(o.isLight||o.isSprite||o.isPoints||o.isLine)junk.push(o)});junk.forEach(o=>o.parent&&o.parent.remove(o));
 // name top-level in order for stability
 g.children.forEach((c,i)=>{ if(!c.name)c.name='part'+String(i).padStart(3,'0'); });
 g.name='Chapmanville';
 { let k=0; const used=new Set(); g.traverse(o=>{ if(o===g)return; const base=(o.name||'').replace(/^Chapmanville \/ /,'').replace(/[^A-Za-z0-9]+/g,'_').replace(/^_|_$/g,'')||(o.isMesh?'mesh':'grp'); let nm='N'+String(k++).padStart(3,'0')+'_'+base; o.name=nm; }); }
 g.traverse(o=>{ if(o.isMesh&&o.geometry&&!o.geometry.name)o.geometry.name=''; });
 log(JSON.stringify(stats.skipped).slice(0,400),stats.expanded.length,stats.kept);
 const ex=new window.GLTFExporter();
 const buf=await new Promise((res,rej)=>ex.parse(g,res,rej,{binary:true,onlyVisible:false,maxTextureSize:2048,includeCustomExtensions:false}));
 const u8=new Uint8Array(buf);let s='';const CH=0x8000;for(let i=0;i<u8.length;i+=CH)s+=String.fromCharCode.apply(null,u8.subarray(i,i+CH));
 const dbg=[...canvasOf.values()].map(c=>c.toDataURL('image/jpeg',.85));
 return {dbg,glb:btoa(s),data,stats:{skipped:stats.skipped,expanded:stats.expanded,kept:stats.kept},bytes:u8.length};
});
fs.mkdirSync(OUT,{recursive:true});if(process.env.DBG)res.dbg.forEach((d,i)=>fs.writeFileSync(S+'/dbg'+i+'.jpg',Buffer.from(d.split(',')[1],'base64')));
fs.writeFileSync(path.join(OUT,'chapmanville.glb'),Buffer.from(res.glb,'base64'));
fs.writeFileSync(path.join(OUT,'chapmanville_data.json'),JSON.stringify(res.data,null,1));
console.log('bytes',res.bytes,'kept',res.stats.kept,'expanded',res.stats.expanded.length);console.log('skipped',res.stats.skipped.join(' ; '));
}finally{await b.close()}})()
