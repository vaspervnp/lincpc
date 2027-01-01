// photo.js - a photograph of the PC as a picture of the CPC (webshare, plan item 244). The browser does it all: page.html
// loads this when a picture is about to be sent, and photo(file) gives what to send instead: a screen file (.scr) as Paint
// writes them, the file as it is, or null. Behind it webshare puts photo.pens(mode of the desktop, its four colours).
var photo=(()=>{
var desk=1,pens=[25,0,15,2],level=[0,128,255]
var colour=c=>[level[(c/3|0)%3],level[c/9|0],level[c%3]]                // (the CPC's 27: green 9, red 3, blue 1)
var wide=[160,320,640],many=[16,4,2],light=(r,g,b)=>.3*r+.59*g+.11*b
var far=(r,g,b,c)=>.3*(r-c[0])**2+.55*(g-c[1])**2+.15*(b-c[2])**2

// the n colours that serve the picture p (r, g, b, r, ...) best, with those in keep among them. A dot can be one colour
// or a mixture of two, the worse the farther they are from each other
function choose(p,n,keep){
 var all=[...Array(27).keys()].map(colour),m=Math.min(1500,p.length/3),step=p.length/3/m,dots=[],pair=[],i,a,b
 for(i=0;i<m;i++){var k=3*(i*step|0);dots.push([p[k],p[k+1],p[k+2]])}
 for(a=0;a<27;a++)for(b=0;b<=a;b++){
  var x=all[a],y=all[b],d=[y[0]-x[0],y[1]-x[1],y[2]-x[2]],l=.3*d[0]**2+.55*d[1]**2+.15*d[2]**2
  pair[a*27+b]=pair[b*27+a]=Float32Array.from(dots,q=>{
   var t=l?Math.min(1,Math.max(0,(.3*d[0]*(q[0]-x[0])+.55*d[1]*(q[1]-x[1])+.15*d[2]*(q[2]-x[2]))/l)):0
   var e=[0,1,2].map(i=>x[i]+t*d[i])                                     // (light counts twice: a picture is known by it)
   return far(q[0],q[1],q[2],e)+2*light(q[0]-e[0],q[1]-e[1],q[2]-e[2])**2+.25*l*t*(1-t)})}
 var has=[...new Set(keep)],fixed=has.length
 var best=set=>{var o=new Float32Array(m).fill(1e9);set.forEach((a,i)=>set.slice(0,i+1).forEach(b=>{var q=pair[a*27+b];for(var k=0;k<m;k++)if(q[k]<o[k])o[k]=q[k]}));return o}
 function add(){                                                        // the one that helps most, and what is then left
  var o=best(has),win=-1,low=1e18
  for(var c=0;c<27;c++)if(!has.includes(c)){
   var s=0,w=[...has,c].map(b=>pair[c*27+b])
   for(var k=0;k<m;k++){var v=o[k];for(var q of w)if(q[k]<v)v=q[k];s+=v}
   if(s<low){low=s;win=c}}
  has.push(win);return low}
 var sum=1e18
 while(has.length<Math.min(n,27))sum=add()
 for(var round=0;round<3;round++){                                      // each once more, now that the others are there
  var was=sum
  for(i=fixed;i<has.length;i++){var c=has.splice(i,1)[0],s=add();if(s>=sum){has.pop();has.push(c)}else sum=s;has.splice(i,0,has.pop())}
  if(sum>=was)break}
 return has}

// p: the picture, wide[mode] x 200 dots, r g b in Float32Array (spoiled). set: the pens' colours. way: 0 none, 1 scattered,
// 2 a pattern. What comes is the pen of each dot
function dots(p,mode,set,way){
 var w=wide[mode],all=set.map(colour),o=new Uint8Array(w*200),bayer=[0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5]
 var gap=mode?mode>1?200:110:60
 for(var y=0;y<200;y++)for(var k=0;k<w;k++){
  var s=way==1&&y&1?-1:1,x=s>0?k:w-1-k,i=3*(y*w+x),r=p[i],g=p[i+1],b=p[i+2],low=1e18,pen=0
  if(way==2){var t=gap*((bayer[(y&3)*4+(x&3)]+.5)/16-.5);r+=t;g+=t;b+=t}
  r=Math.min(295,Math.max(-40,r));g=Math.min(295,Math.max(-40,g));b=Math.min(295,Math.max(-40,b))
  for(var c=0;c<all.length;c++){var d=far(r,g,b,all[c]);if(d<low){low=d;pen=c}}
  o[y*w+x]=pen
  if(way!=1)continue
  var q=all[pen],e=[r-q[0],g-q[1],b-q[2]]
  for(var [dx,dy,f] of [[s,0,.4],[-s,1,.17],[0,1,.28],[s,1,.06]]){
   var xx=x+dx;if(xx<0||xx>=w||y+dy>199)continue
   var j=3*((y+dy)*w+xx);p[j]+=e[0]*f;p[j+1]+=e[1]*f;p[j+2]+=e[2]*f}}
 return o}

// the pens' colours for a picture. Mode 0 keeps the desktop's four in pens 0 to 3, so Paint shows it as it is; with fewer
// colours they lie as light and dark as the desktop's do, and it can be made out in Paint's window too
function colours(p,mode,own){
 if(!mode)return [...pens,...choose(p,16,pens).filter(c=>!pens.includes(c)),...Array(16).fill(0)].slice(0,16)
 var n=many[mode],d=pens.slice(0,n)
 if(!own)return d
 var got=choose(p,n,[]).sort((a,b)=>a-b),by=[...d.keys()].sort((a,b)=>d[a]-d[b]||a-b),o=[]
 by.forEach((pen,i)=>o[pen]=got[i])
 return o}

// a file of Paint's: an AMSDOS header, the screen's 16K, and in bytes that no line uses the mode and the colours
function scr(o,mode,set,name){
 var f=new Uint8Array(128+16384),w=wide[mode],each=w/80,s=0,i,x,y
 var n=name.toUpperCase().split('.');(n[0].slice(0,8).padEnd(8)+(n[1]||'').slice(0,3).padEnd(3)).split('').forEach((c,i)=>f[1+i]=c.charCodeAt())
 f[18]=2;f[22]=0xC0;f[25]=f[65]=0x40
 for(i=0;i<67;i++)s+=f[i]
 f[67]=s&255;f[68]=s>>8
 for(y=0;y<200;y++)for(x=0;x<w;x++){
  var v=o[y*w+x],k=x%each
  f[128+(y&7)*2048+(y>>3)*80+(x/each|0)]|=mode>1?v<<7-k:mode?(v&1)<<7-k|(v>>1)<<3-k:((v&1)<<7|(v&2)<<2|(v&4)<<3|(v&8)>>2)>>k}
 f.set([mode,...[...set,...Array(16).fill(0)].slice(0,16),76,67,80],128+2000)
 return f}

// ---- the panel -------------------------------------------------------------------------------------------------
// opt: what was chosen last, kept in the browser
var opt={fill:0,part:50,way:1,own:1,bright:0,contrast:0,rich:10,auto:1}
function take(img,o){                                                   // the picture, as large as the screen: r g b
 var w=wide[o.mode],c=document.createElement('canvas'),iw=img.naturalWidth||320,ih=img.naturalHeight||200,s=Math[o.fill?'max':'min'](320/iw,200/ih)
 var big=c.getContext('2d',{willReadFrequently:true}),tw=iw*s,th=ih*s,px=(320-tw)*(o.fill?o.part/100:.5),py=(200-th)*(o.fill?o.part/100:.5)
 // by halves down to twice the size, or dots would be left out
 var from=img,fw=iw,fh=ih
 while(fw>2*Math.max(tw*w/320,1)&&fh>2*Math.max(th,1)&&fw>64){
  var h=document.createElement('canvas');h.width=Math.ceil(fw/2);h.height=Math.ceil(fh/2)
  h.getContext('2d').drawImage(from,0,0,h.width,h.height);from=h;fw=h.width;fh=h.height}
 c.width=w;c.height=200;big.fillStyle='#000';big.fillRect(0,0,w,200);big.imageSmoothingQuality='high'
 big.setTransform(w/320,0,0,1,0,0);big.fillStyle='#fff';big.fillRect(px,py,tw,th);big.drawImage(from,px,py,tw,th)
 var d=big.getImageData(0,0,w,200).data,p=new Float32Array(w*600),l=[],i,j,lo=0,hi=255
 var inside=(x,y)=>x*320/w>=px&&x*320/w<px+tw&&y>=py&&y<py+th
 for(i=j=0;i<d.length;i+=4,j+=3){p[j]=d[i];p[j+1]=d[i+1];p[j+2]=d[i+2];if(i%28==0&&inside(i/4%w,i/4/w|0))l.push(light(d[i],d[i+1],d[i+2]))}
 if(o.auto&&l.length){l.sort((a,b)=>a-b);lo=l[l.length/100|0];hi=l[l.length-1-(l.length/100|0)];if(hi-lo<30){lo=0;hi=255}}
 var k=255/(hi-lo)*2**(o.contrast/50),mid=127.5,rich=1+o.rich/50
 for(i=0;i<p.length;i+=3){
  if(!inside(i/3%w,i/3/w|0))continue
  var g=light(p[i],p[i+1],p[i+2])
  for(j=0;j<3;j++)p[i+j]=Math.min(255,Math.max(0,((g+(p[i+j]-g)*rich-(lo+hi)/2)*k)+mid+o.bright*1.5))}
 return p}
function make(img,o,name){
 var p=take(img,o),set=colours(p,o.mode,o.own),d=dots(p,o.mode,set,o.way)
 return{dots:d,set,file:scr(d,o.mode,set,name)}}
function draw(c,m,mode){                                                // as the CPC shows it
 var w=wide[mode],x=c.getContext('2d'),all=m.set.map(colour),i=x.createImageData(640,400),d=i.data
 for(var n=0;n<256000;n++){var q=all[m.dots[(n/1280|0)*w+((n%640)*w/640|0)]],k=4*n;d[k]=q[0];d[k+1]=q[1];d[k+2]=q[2];d[k+3]=255}
 x.putImageData(i,0,0)}
function open(file){
 return new Promise(k=>{var i=new Image;i.onload=()=>k(i);i.onerror=()=>k(null);i.src=URL.createObjectURL(file)})}
async function photo(file){
 var img=await open(file)
 if(!img)return file                                                    // (the browser does not know it: as it is)
 try{Object.assign(opt,JSON.parse(localStorage.lincpc_photo||'{}'))}catch(e){}
 opt.mode??=desk
 var b=document.createElement('div'),sel=(k,t,l)=>`<label>${t} <select name=${k}>${l.map((x,i)=>`<option value=${i}>${x}`).join('')}</select></label> `
 var bar=(k,t)=>`<label>${t} <input type=range name=${k} min=${k=='part'?0:-50} max=${k=='part'?100:50}></label> `
 b.id='photo'
 b.innerHTML=`<style>#photo{position:fixed;inset:0;overflow:auto;background:#222;color:#eee;padding:1em;text-align:center}
#photo canvas{width:640px;max-width:100%;image-rendering:pixelated;border:1px solid #666}#photo label{background:none;color:inherit;border:0;padding:.2em .5em}
#photo select,#photo input{font:inherit;vertical-align:middle;max-width:12em}#photo [hidden]{display:none}</style><canvas width=640 height=400></canvas><p>`+
 sel('mode','Colours',['16 (Mode 0)','4 (Mode 1)','2 (Mode 2)'])+sel('own','of',['the desktop','the picture'])+sel('way','Shades',['none','scattered','a pattern'])+
 sel('fill','Size',['all of it','the whole screen'])+bar('part','Part')+'<br>'+bar('bright','Light')+bar('contrast','Contrast')+bar('rich','Colour')+
 `<p id=note></p><p><label>Name <input name=name maxlength=14 size=14></label> <button value=go>Send it for the Amstrad</button> <button value=as>Send the file as it is</button> <button value=no>Leave it out</button>`
 document.body.append(b)
 var q=s=>b.querySelector(s),all=[...b.querySelectorAll('select,input[type=range]')],name=q('[name=name]'),m,late
 name.value=(file.name.replace(/\.[^.]*$/,'').normalize('NFD').replace(/[^0-9A-Za-z_-]/g,'').slice(0,8).toLowerCase()||'photo')+'.scr'
 function show(){
  late=0
  m=make(img,opt,name.value);draw(q('canvas'),m,opt.mode)
  q('[name=part]').parentNode.hidden=!opt.fill;q('[name=own]').parentNode.hidden=!opt.mode
  q('#note').textContent=opt.mode==desk?'Paint opens it on this desktop.':'The desktop is in Mode '+desk+' now: Paint opens it on one in Mode '+opt.mode+'. From a console scrview shows it in any case.'}
 all.forEach(e=>{e.value=opt[e.name];e.oninput=()=>{opt[e.name]=+e.value;late=late||setTimeout(show,30)}})
 show()
 var what=await new Promise(k=>b.querySelectorAll('button').forEach(e=>e.onclick=()=>k(e.value)))
 if(late){clearTimeout(late);show()}
 try{localStorage.lincpc_photo=JSON.stringify(opt)}catch(e){}
 b.remove();URL.revokeObjectURL(img.src)
 if(what=='no')return null
 var n=name.value.trim()||'photo.scr'
 if(!/\.scr$/i.test(n))n=n.replace(/\..*$/,'').slice(0,10)+'.scr'
 return what=='as'?file:new File([scr(m.dots,opt.mode,m.set,n)],n)}
photo.pens=(mode,...c)=>{desk=mode;if(c.length==4)pens=c}
photo.parts={choose,dots,colours,scr,colour}                            // (for tests/webshare.py)
return photo})()
if(typeof module!='undefined')module.exports=photo
