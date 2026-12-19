"""Render the local HTML with a throwaway headless browser profile. No service, remote debugging or web requests."""
from paths import *
import subprocess,re
def verify(tag,method='view',width='1440',height='960',focus='bookmarks-cafe'):
    out=scratch(tag,2)
    assert method in ('view','controls') and width.isdigit() and height.isdigit()
    page=here/'gallery.html'
    start=page.as_uri()+'#'+focus
    if method=='controls':
        html=page.read_text(encoding='utf8').replace('<head>','<head><base href="'+here.as_uri()+'/">',1)
        src=(here/'viewer.js').read_text(encoding='utf8')
        test=r"""
        try{
            const observed=[];
            function check(condition,why){if(!condition)throw Error(why);}
            for(const [section,collectionViews] of Object.entries(sets)){
                collection(section);
                check(get('rail').children.length===collectionViews.length,'card count');
                check(new Set(collectionViews.map(row=>row.key)).size===collectionViews.length,'unique view addresses');
                for(let i=0;i<collectionViews.length;i++){
                    get('rail').children[i].click();
                    const r=current();
                    check(r===collectionViews[i],'selection');
                    const files=[get('right').src,get('rail').children[i].firstChild.src];
                    check(get('engine').href===get('right').src,'full link');
                    for(const [name,link] of r.sources){
                        const select=get('compare');
                        select.value=name; select.dispatchEvent(new Event('change'));
                        check(get('source').href===get('left').src,'reference link');
                        check(!get('source').hidden,'visible reference');
                        files.push(get('left').src);
                    }
                    if(r.linear)files.push(get('linear').href);
                    observed.push([section,r.key,files]);
                }
                get('next').click();check(state.index===0,'next wrap');
                get('prev').click();check(state.index===collectionViews.length-1,'prev wrap');
            }
            collection('bookmarks');
            for(const mode of ['pair','single','wipe']){
                document.querySelector('[data-mode="'+mode+'"]').click();
                check(get('stage').className===mode,'layout');
            }
            get('wipe').value=268;get('wipe').dispatchEvent(new Event('input'));
            check(get('stage').style.getPropertyValue('--reveal')==='26.8%','position');
            collection('track');get('scrub').value=9;get('scrub').dispatchEvent(new Event('input'));
            check(current().key==='pan09','track');
            document.body.textContent='REVIEW_FILES'+JSON.stringify(observed)+'REVIEW_END';
        }catch(e){document.body.textContent='FAILED '+e.stack}
        """
        html=html.replace('<script defer src="viewer.js"></script>','').replace('</body>','<script>'+src+'\n'+test+'</script></body>')
        (out/'test.html').write_text(html,encoding='utf8')
        start=(out/'test.html').as_uri()
    exe=Path('C:/Program Files/Google/Chrome/Application/chrome.exe')
    flags=['--headless','--disable-gpu','--disable-background-networking','--disable-extensions','--disable-component-update',
           '--no-first-run','--no-default-browser-check','--disable-sync','--metrics-recording-only','--disable-default-apps',
           '--host-resolver-rules=MAP * ~NOTFOUND',
           '--user-data-dir='+str(out/'Profile'),'--window-size='+width+','+height,'--hide-scrollbars',
           '--virtual-time-budget=5000','--dump-dom' if method=='controls' else '--screenshot='+str(out/'preview.png'),start]
    assert exe.is_file() and out.resolve()==out
    tmp=out/'Temp';tmp.mkdir()
    job=subprocess.run([str(exe),*flags],cwd=out,env=env(tmp),capture_output=True,creationflags=subprocess.CREATE_NO_WINDOW,timeout=100)
    (out/'browser.log').write_bytes(job.stderr)
    assert job.returncode==0,job.stderr[-450:]
    if method=='controls':
        from urllib.parse import urlsplit,unquote
        dom=job.stdout.decode('utf8',errors='replace')
        (out/'dom.txt').write_text(dom,encoding='utf8')
        m=re.search('REVIEW_FILES(.+?)REVIEW_END',dom)
        assert m,dom[-700:]
        records=json.loads(m[1])
        files=set()
        for group,key,links in records:
            for link in links:
                url=urlsplit(link)
                assert url.scheme=='file' and url.netloc==''
                file=Path(unquote(url.path).lstrip('/'))
                assert file.resolve()==file and (file.is_relative_to(lab) or file==target)
                files.add(file)
        missing=[f for f in sorted(files) if not f.is_file()]
        print(len(records),'cards',len(files),'unique image links',len(missing),'missing')
        write(out/'check.json',dict(files=sorted(files),missing=missing,views=records,
              hashes={p.name:sha(p) for p in [page,here/'viewer.css',here/'viewer.js']}))
        if missing:raise ValueError(missing[:3])
    else:
        assert (out/'preview.png').is_file()
        print(out/'preview.png')
if __name__=='__main__':verify(*sys.argv[1:])
