/* Optional real-browser tests. See docs/WEBGL2_DEMO.md for setup. */
import assert from 'node:assert/strict';
import { createServer } from 'node:http';
import { readFile } from 'node:fs/promises';
import { createRequire } from 'node:module';
import path from 'node:path';
const require = createRequire(path.resolve(process.env.M3_BROWSER_MODULES || '.cache/webgl', 'package.json'));
const { chromium: playwright } = require('playwright-core');
const chromium = (await import(require.resolve('@sparticuz/chromium'))).default;
const backendSource = await readFile(new URL('../backends/webgl2/m3-webgl2-backend.js', import.meta.url));
const demoSource = await readFile(new URL('../demo/webgl2/index.html', import.meta.url));
const server = createServer((req, res) => {
    const isBackend = req.url.endsWith('.js');
    res.setHeader('Content-Type', isBackend ? 'text/javascript' : 'text/html');
    res.end(isBackend ? backendSource : req.url.includes('/demo/') ? demoSource : '<canvas width="64" height="64"></canvas>');
});
await new Promise(resolve => server.listen(0, '0.0.0.0', resolve));
let browser;
try {
    browser = await playwright.launch({executablePath: await chromium.executablePath(), args: chromium.args, headless: true});
    const page = await browser.newPage();
    const errors = [];
    page.on('pageerror', e => errors.push(String(e)));
    page.on('console', msg => { if (msg.type() === 'error') errors.push(msg.text()); });
    await page.goto(`http://127.0.0.1:${server.address().port}`);
    const result = await page.evaluate(async () => {
        const {WebGL2Backend, SHADING, makeCubeMesh, shadowConfig, directionalShadow} = await import('/backend.js');
        const gl = document.querySelector('canvas').getContext('webgl2', {antialias:false});
        if (!gl) throw new Error('WebGL2 context unavailable');
        let checks=0;
        function check(value, message) { checks++; if (!value) throw new Error(message); }
        function near(a,b,msg) { check(Math.abs(a-b)<=2, `${msg}: ${a} != ${b}`); }
        const r = new WebGL2Backend(gl);
        r.setViewport(0,0,64,64);
        const id = new Float32Array([1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1]);
        const frame={view:id,proj:id,lights:{ambient:[0.5,0.5,0.5],directional:[]}};
        const mesh={positions:[-1,-1,0, 3,-1,0, -1,3,0],normals:[0,0,1,0,0,1,0,0,1],
            colors:new Array(9).fill(0.5),uvs:[0,0,2,0,0,2],indices:[0,1,2],vertexCount:3,indexCount:3};
        const g=r.createGeometry(mesh);
        check(!!g,'UV geometry'); check(makeCubeMesh(1).uvs.length===48,'cube UVs');
        check(r.createGeometry({...mesh,uvs:[0,0]})===null,'reject short UVs');
        check(r.createGeometry({...mesh,uvs:[NaN,0,0,0,0,0]})===null,'reject NaN');
        check(r.createGeometry({...mesh,indices:[0,1,3]})===null,'reject bad indices');
        const pixels=new Uint8Array([255,0,0,255,0,255,0,128,0,0,255,64,255,255,255,0]);
        // Resource methods own binding state, just like submit/createGeometry.
        // Upload/configuration must work with a nonzero active unit and must
        // configure the requested resource rather than an unrelated binding.
        gl.activeTexture(gl.TEXTURE3);
        const unrelated=gl.createTexture();
        gl.bindTexture(gl.TEXTURE_2D,unrelated);
        gl.pixelStorei(gl.UNPACK_ALIGNMENT,8);
        const t=r.createTexture({pixels,width:2,height:2,format:'rgba8'});
        check(!!t,'RGBA upload on nondefault texture unit');
        check(gl.getParameter(gl.UNPACK_ALIGNMENT)===8,'temporary upload alignment restored');
        gl.bindTexture(gl.TEXTURE_2D,unrelated);
        check(gl.getTexParameter(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER)===gl.LINEAR,'unrelated texture unchanged');
        gl.activeTexture(gl.TEXTURE5);
        gl.bindTexture(gl.TEXTURE_2D,unrelated);
        check(r.setTextureFilter(t,'linear'),'configure filter on another active unit');
        check(r.setTextureWrap(t,'clamp'),'configure wrap on another active unit');
        gl.bindTexture(gl.TEXTURE_2D,t.handle);
        check(gl.getTexParameter(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER)===gl.LINEAR,'requested texture filter');
        check(gl.getTexParameter(gl.TEXTURE_2D,gl.TEXTURE_WRAP_S)===gl.CLAMP_TO_EDGE,'requested texture wrap');
        r.setTextureFilter(t,'nearest'); r.setTextureWrap(t,'repeat');
        gl.deleteTexture(unrelated);
        pixels.fill(0); // source not retained
        check(r.createTexture({pixels,width:0,height:2,format:'rgba8'})===null,'bad dimensions');
        check(r.createTexture({pixels,width:2,height:2,format:'invalid'})===null,'bad format');
        check(r.createTexture({pixels:pixels.subarray(1),width:2,height:2,format:'rgba8'})===null,'bad byte count');
        check(r.createTexture({pixels,width:0xffffffff,height:0xffffffff,format:'rgba8'})===null,'oversize');
        check(!r.setTextureFilter(t,'bad'),'bad filter'); check(!r.setTextureWrap(t,'bad'),'bad wrap');
        function pixel(x,y) { const p=new Uint8Array(4); gl.readPixels(x,y,1,1,gl.RGBA,gl.UNSIGNED_BYTE,p); return p; }
        function draw(geo,shader,texture=t,diffuse=[0.8,0.6,0.4]) {
            r.beginFrame(frame); check(r.submit(frame,{model:id,material:{diffuse,texture}},geo,shader),'submit');
            r.endFrame(frame); check(gl.getError()===gl.NO_ERROR,'GL error');
        }
        for (const mode of Object.values(SHADING)) {
            const s=r.createShader(mode); check(!!s,`${mode} compile and link`);
            draw(g,s);
            for (const [x,y,c] of [[16,16,0],[48,16,1],[16,48,2]]) {
                const p=pixel(x,y); const d=[0.8,0.6,0.4];
                for (let k=0;k<3;k++) near(p[k],k===c?255*d[k]*0.5*0.5:0,'texture*diffuse*vertex*light');
            }
            draw(g,s,null); const p=pixel(16,16);
            near(p[0],255*0.8*0.5*(mode==='flat'?1:0.5),'untextured legacy');
            const noUV=r.createGeometry({...mesh,uvs:undefined}); draw(noUV,s);
            near(pixel(16,16)[0],p[0],'no UV fallback'); r.destroyGeometry(noUV);
        }
        const s=r.createShader(SHADING.GOURAUD);
        // Use constant UVs to test exact filtering and boundary conventions.
        function sample(u,v,expected,texture=t) {
            const geo=r.createGeometry({...mesh,uvs:[u,v,u,v,u,v]}); draw(geo,s,texture,[1,1,1]);
            const p=pixel(32,32);
            for(let c=0;c<3;c++) near(p[c],expected[c]*255*0.25,'sampling');
            r.destroyGeometry(geo);
        }
        sample(-0.25,1.25,[0,1,0]); sample(1,1,[1,0,0]);
        check(r.setTextureWrap(t,'clamp'),'clamp'); sample(1,1,[1,1,1]); sample(-1,1,[0,0,1]);
        check(r.setTextureFilter(t,'linear'),'linear'); sample(0.5,0.5,[0.5,0.5,0.5]);
        sample(0.375,0.25,[0.75,0.25,0]); sample(0,0,[1,0,0]);
        r.setTextureWrap(t,'repeat'); sample(0,0,[0.5,0.5,0.5]);
        // Same longitude/latitude endpoint cases as the native sphere tests:
        // repeat joins seam edges and both V endpoints, clamp separates poles.
        const stripes=r.createTexture({pixels:new Uint8Array([
            0,0,0,85,0,0,170,0,0,255,0,0,
            0,255,0,85,255,0,170,255,0,255,255,0,
        ]),width:4,height:2,format:'rgb8'});
        check(!!stripes,'sphere seam test texture');
        for (const filter of ['nearest','linear']) {
            r.setTextureFilter(stripes,filter);
            const edge=filter==='linear' ? 0.5 : 0;
            sample(0,0.25,[edge,0,0],stripes); sample(1,0.25,[edge,0,0],stripes);
            const row=filter==='linear' ? 0.5 : 0;
            sample(0.375,0,[1/3,row,0],stripes); sample(0.375,1,[1/3,row,0],stripes);
            r.setTextureWrap(stripes,'clamp');
            sample(0.375,0,[1/3,0,0],stripes); sample(0.375,1,[1/3,1,0],stripes);
            r.setTextureWrap(stripes,'repeat');
        }
        r.destroyTexture(stripes);
        // RGB rows with 3 bytes require UNPACK_ALIGNMENT=1.
        const rgb=r.createTexture({pixels:new Uint8Array([10,20,30,100,150,200]),width:1,height:2,format:'rgb8'});
        check(!!rgb,'RGB upload'); draw(g,s,rgb,[1,1,1]);
        near(pixel(16,16)[0],10*0.25,'RGB copied/alignment');
        r.destroyTexture(rgb); check(!gl.isTexture(rgb.handle),'RGB deletion');
        // Perspective-correct UV on a triangle with unequal clip W.
        const persp=new Float32Array([1,0,0,0,0,1,0,0,0,0,-1.020202,-1,0,0,-0.2020202,0]);
        const pg=r.createGeometry({...mesh,positions:[-0.8,-0.8,-1,3.2,-3.2,-4,-0.8,0.8,-1],uvs:[0,0,1,0,0,1]});
        frame.proj=persp; r.setTextureFilter(t,'nearest'); r.setTextureWrap(t,'clamp');
        draw(pg,s,t,[1,1,1]);
        // Native top-origin pixel (38,48) corresponds to GL (38,15).
        const p=pixel(38,15); check(p[0]>50 && p[1]===0,'perspective UV (affine would be green)');
        r.destroyGeometry(pg);
        // Dedicated light targets reuse submit/depth testing and never clear camera.
        const shadowMesh={positions:[-1,-1,0,3,-1,0,-1,3,0],normals:[0,0,1,0,0,1,0,0,1],
            indices:[0,1,2],vertexCount:3,indexCount:3};
        const receiver=r.createGeometry(shadowMesh);
        const caster=r.createGeometry({...shadowMesh,positions:[-0.32,-0.32,0,0.96,-0.32,0,-0.32,0.96,0]});
        // At 3x3 resolution only the center texel is covered.
        const sc=directionalShadow([0,0,2],[0,0,1],-1,1,-1,1,0,4,
            {enabled:true,resolution:3,bias:0,pcfRadius:1});
        check(shadowConfig().pcfRadius===1,'default 3x3 PCF');
        check(r.createDepthTarget(0)===null && r.createDepthTarget(8193)===null,'invalid depth target');
        const st=r.createDepthTarget(3), st2=r.createDepthTarget(3);
        check(!!st && !!st2 && st!==st2,'independent FBO depth targets');
        const foreign=new WebGL2Backend(gl);
        check(!foreign.setDepthTarget(st),'foreign depth target rejected'); foreign.destroy();
        check(!r.setShadow(4,st,sc),'invalid shadow light');
        check(!r.setShadow(0,st,{...sc,resolution:4}),'shadow size mismatch');
        check(!r.setShadow(0,st,{...sc,pcfRadius:5}),'bad PCF radius');
        check(!r.setShadow(0,st,{...sc,bias:NaN}),'bad bias');
        const cf={view:id,proj:id,lights:{ambient:[0.1,0.1,0.1],directional:[{direction:[0,0,1],color:[0.6,0.6,0.6]}]}};
        const lf={...cf,view:sc.view,proj:sc.proj};
        const model=z=>{const m=new Float32Array(id);m[14]=z;return m;};
        const sd=z=>({model:model(z),material:{diffuse:[1,1,1]}});
        for(const mode of Object.values(SHADING)) {
            const shader=r.createShader(mode);
            r.beginFrame(cf);r.submit(cf,sd(-0.5),receiver,shader);r.endFrame(cf);
            const before=pixel(32,32);near(before[0],255*0.7,'baseline lighting');
            check(r.setDepthTarget(st),'bind light target');
            check(!r.setShadow(0,st,sc),'cannot sample active writer');
            r.beginFrame(lf);
            check(!r.setDepthTarget(null),'mid-frame target switch rejected');
            check(r.createDepthTarget(3)===null,'mid-frame target allocation rejected');
            r.destroyDepthTarget(st);check(r._depthTargets.has(st),'mid-frame deletion ignored');
            r.submit(lf,sd(0.5),caster,shader);
            r.submit(lf,sd(-0.5),caster,shader); // nearest must win, independent of order
            r.submit(lf,sd(3),receiver,shader); // outside light near plane: clipped
            r.endFrame(lf);
            check(r.setDepthTarget(null),'restore camera');
            near(pixel(32,32)[0],before[0],'shadow pass preserves camera color');
            // Probe retained camera depth without clearing it: the farther draw
            // must fail LESS. submit intentionally used without beginFrame here.
            r.submit(cf,{model:model(0),material:{diffuse:[0,0,1]}},receiver,shader);
            near(pixel(32,32)[0],before[0],'shadow pass preserves camera depth');
            function shadowDraw(config,target=st) {
                check(r.setShadow(0,target,config),'bind shadow');
                r.beginFrame(cf);r.submit(cf,sd(-0.5),receiver,shader);r.endFrame(cf);
                check(gl.getError()===gl.NO_ERROR,'shadow GL error');
                return pixel(32,32)[0];
            }
            near(shadowDraw(sc),255*(0.1+0.6*8/9),'3x3 comparison average');
            near(shadowDraw({...sc,pcfRadius:0}),255*0.1,'hard shadow, ambient preserved');
            near(shadowDraw({...sc,pcfRadius:0,bias:0.251}),255*0.7,'normalized depth bias');
            near(shadowDraw({...sc,enabled:false}),before[0],'disabled shadow compatibility');
            near(shadowDraw(sc,st2),before[0],'second empty map independent');
            const outside=new Float32Array(sc.view);outside[12]=4;
            near(shadowDraw({...sc,view:outside}),before[0],'outside XY projection lit');
            outside[12]=0;outside[14]=5;
            near(shadowDraw({...sc,view:outside}),before[0],'outside Z projection lit');
            check(r.setShadow(0,null,null),'detach shadow');
        }
        // PCF taps outside the map count as lit (not clamp-to-edge shadows).
        check(r.setDepthTarget(st2),'bind full-map caster target');
        r.beginFrame(lf);r.submit(lf,sd(0.5),receiver,s);r.endFrame(lf);
        check(r.setDepthTarget(null),'restore for border test');
        const borderView=new Float32Array(sc.view);
        borderView[12]=-1.01; borderView[13]=-1.01;
        check(r.setShadow(0,st2,{...sc,view:borderView}),'bind border projection');
        r.beginFrame(cf);r.submit(cf,sd(-0.5),receiver,s);r.endFrame(cf);
        near(pixel(32,32)[0],255*(0.1+0.6*5/9),'PCF border taps lit');
        check(gl.getError()===gl.NO_ERROR,'border GL state');
        // Incomplete FBO allocation fails cleanly without registering a resource.
        const originalStatus=gl.checkFramebufferStatus.bind(gl);
        gl.checkFramebufferStatus=()=>gl.FRAMEBUFFER_UNSUPPORTED;
        const targetCount=r._depthTargets.size;
        check(r.createDepthTarget(3)===null,'incomplete FBO rejected');
        check(r._depthTargets.size===targetCount,'failed FBO not registered');
        gl.checkFramebufferStatus=originalStatus;
        const depthHandle=st.handle, depthFBO=st.framebuffer;
        check(r.setShadow(0,st,sc),'bind before deletion');
        check(r.setDepthTarget(st),'activate before deletion');
        r.destroyDepthTarget(st);
        check(!gl.isTexture(depthHandle) && !gl.isFramebuffer(depthFBO),'depth resource deletion');
        check(r._depthTarget===null && r._shadows[0]===null,'deletion restores camera and detaches');
        check(!r.setDepthTarget(st) && !r.setShadow(0,st,sc),'stale handles rejected');
        const remainingDepth=st2.handle;
        r.destroyGeometry(receiver);r.destroyGeometry(caster);
        const handle=t.handle; r.destroyTexture(t); check(!gl.isTexture(handle),'texture deletion');
        check(!r.setTextureFilter(t,'linear'),'destroyed resource rejected');
        const live=r.createTexture({pixels:new Uint8Array([1,2,3]),width:1,height:1,format:'rgb8'});
        const liveHandle=live.handle;
        r.destroy(); check(!gl.isTexture(remainingDepth),'depth cleanup'); check(!gl.isTexture(liveHandle),'backend texture cleanup'); check(r._textures.size===0 && r._geometries.size===0,'backend teardown');
        check(gl.getError()===gl.NO_ERROR,'final GL error');
        return {checks,renderer:gl.getParameter(gl.RENDERER)};
    });
    await page.goto(`http://127.0.0.1:${server.address().port}/demo/webgl2/index.html`);
    await page.waitForFunction(() => document.getElementById('stat-fps').textContent.includes('fps'));
    await page.keyboard.press('KeyG');
    await page.waitForFunction(() => document.getElementById('shading').value === 'gouraud');
    await page.evaluate(() => new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve))));
    assert.equal(await page.evaluate(() => document.querySelector('canvas').getContext('webgl2').getError()), 0);
    assert.deepEqual(errors, []);
    console.log(`WebGL2: ${result.checks} checks passed + demo smoke test (${result.renderer})`);
} finally {
    if (browser) await browser.close();
    await new Promise(resolve => server.close(resolve));
}
