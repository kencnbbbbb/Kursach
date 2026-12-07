"""Оформление готового содержания по пользовательскому образцу Word.

Пример: python tools/style_report_from_reference.py --reference /path/sample.docx
Исходный образец не меняется и в репозиторий не включается.
"""
from pathlib import Path
from copy import deepcopy
import argparse, hashlib, json, re, zipfile
from lxml import etree as E
from PIL import ImageFont
import os

FONT_DIR=Path(os.environ.get("SALES_FONT_DIR","/System/Library/Fonts/Supplemental"))
CODE_FONT=ImageFont.truetype(str(FONT_DIR/"Times New Roman.ttf"),100)

def wrapped_code(value):
    lines=[]
    while CODE_FONT.getlength(value)>4250:
        end=1
        while end<len(value) and CODE_FONT.getlength(value[:end+1])<=4250:end+=1
        spaces=[i+1 for i,c in enumerate(value[:end]) if c.isspace() and i>0]
        if spaces and spaces[-1]>end//2:end=spaces[-1]
        lines.append(value[:end]);value=value[end:]
    return lines+[value]

ROOT=Path(__file__).resolve().parents[1]
NS={'w':'http://schemas.openxmlformats.org/wordprocessingml/2006/main',
    'r':'http://schemas.openxmlformats.org/officeDocument/2006/relationships',
    'wp':'http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing',
    'a':'http://schemas.openxmlformats.org/drawingml/2006/main'}
W='{'+NS['w']+'}';R='{'+NS['r']+'}';REL='{http://schemas.openxmlformats.org/package/2006/relationships}'
TITLE='Разработка защищенной информационной системы учета продаж с функциями контроля целостности транзакций'

def text(el):return ''.join(el.xpath('.//w:t/text()',namespaces=NS))
def serialize(el):return E.tostring(el,xml_declaration=True,encoding='UTF-8',standalone=True)
def child(el,name,**attrs):
 c=el.find(W+name)
 if c is None:c=E.SubElement(el,W+name)
 for k,v in attrs.items():c.set(W+k,str(v))
 return c

def replace_span(el,old,new):
 """Change text nodes in place; keep the run/paragraph properties and drawings."""
 while True:
  nodes=el.xpath('.//w:t',namespaces=NS);joined=''.join(n.text or '' for n in nodes);start=joined.find(old)
  if start<0:return
  end=start+len(old);offset=0;inserted=False
  for n in nodes:
   value=n.text or '';left=offset;right=left+len(value);offset=right
   if right<=start or left>=end:continue
   prefix=value[:max(0,start-left)];suffix=value[max(0,end-left):]
   n.text=prefix+(new if not inserted else '')+suffix;n.set('{http://www.w3.org/XML/1998/namespace}space','preserve');inserted=True

def clean_p(proto,value):
 p=deepcopy(proto)
 for c in list(p):
  if c.tag!=W+'pPr':p.remove(c)
 run=E.SubElement(p,W+'r');source=proto.find('.//'+W+'rPr')
 if source is not None:run.append(deepcopy(source))
 add_text(run,value)
 return p

def add_text(run,value):
 for i,part in enumerate(value.split('\t')):
  if i:E.SubElement(run,W+'tab')
  t=E.SubElement(run,W+'t');t.text=part;t.set('{http://www.w3.org/XML/1998/namespace}space','preserve')

def ppr(p):
 pp=p.find(W+'pPr')
 if pp is None:pp=E.Element(W+'pPr');p.insert(0,pp)
 return pp

def font(p,size=12,bold=None):
 for run in p.xpath('.//w:r',namespaces=NS):
  rp=run.find(W+'rPr')
  if rp is None:rp=E.Element(W+'rPr');run.insert(0,rp)
  f=child(rp,'rFonts')
  for key in list(f.attrib):
   if 'theme' in key.lower():del f.attrib[key]
  for k in ['ascii','hAnsi','cs','eastAsia']:f.set(W+k,'Times New Roman')
  child(rp,'sz',val=size*2);child(rp,'szCs',val=size*2);child(rp,'color',val='000000')
  if bold is not None:child(rp,'b',val='1' if bold else '0')

def build(reference,content,output,mapping_path):
 if reference.resolve()==output.resolve():raise ValueError('Выходной файл должен отличаться от исходного образца')
 with zipfile.ZipFile(reference) as z:base={n:z.read(n) for n in z.namelist()}
 with zipfile.ZipFile(content) as z:own={n:z.read(n) for n in z.namelist()}
 ref=E.fromstring(base['word/document.xml']);rb=ref.find(W+'body');original_children=list(rb)
 paras=rb.findall(W+'p');regular=paras[87];major=paras[100];minor=paras[101];center=paras[86];code=paras[670]
 caption=next(p for p in paras if text(p).startswith('Рисунок 1.1'))
 image_proto=next(p for p in paras[100:] if p.xpath('.//wp:inline',namespaces=NS))
 toc=deepcopy(rb.find(W+'sdt'));tc=toc.find(W+'sdtContent');toc_head=deepcopy(tc[0]);toc_entry=deepcopy(tc[2]);toc_sub=deepcopy(tc[4])
 # Keep the actual front matter, including floating DrawingML/VML task-sheet fields.
 front=[]
 for c in original_children:
  if c.tag==W+'sdt':break
  front.append(deepcopy(c))
 section2=deepcopy(rb.find(W+'sectPr'))
 # The paragraph after TOC carries the same section break as in the reference.
 after_toc=original_children[original_children.index(rb.find(W+'sdt'))+1:]
 toc_break=next(deepcopy(c) for c in after_toc if c.find('.//'+W+'sectPr') is not None)
 for c in list(rb):rb.remove(c)
 for c in front:rb.append(c)
 old_topic=re.search('«(.+?)»',text(paras[17])).group(1)
 old_student=re.search('«([^»]+)»',text(paras[27])).group(1)
 dative_box=paras[64].xpath('.//w:txbxContent',namespaces=NS)[0]
 old_dative=text(dative_box)
 old_group=re.search(r'АБ-\d+',text(paras[26])).group(0)
 replace_span(rb,old_topic,TITLE)
 replace_span(rb,old_dative,'Белякову Максиму')
 replace_span(rb,old_student,'Беляков Максим')
 replace_span(rb,old_group,'АБ-522');replace_span(rb,text(paras[41]),'Новосибирск 2026')
 for table in rb.findall(W+'tbl'):
  for date in re.findall(r'\d{2}\.\d{2}\.20\d{2}\s*г\.',text(table)):
   replace_span(table,date,'____________')
 for node in rb.xpath('.//w:bookmarkStart|.//w:bookmarkEnd',namespaces=NS):node.getparent().remove(node)
 for c in list(tc):tc.remove(c)
 tc.append(toc_head);rb.append(toc);rb.append(toc_break)
 source=E.fromstring(own['word/document.xml']).find(W+'body');blocks={};current=None
 for c in source:
  st=c.find('w:pPr/w:pStyle',NS)
  if st is not None and st.get(W+'val')=='Heading1':
   current=text(c);blocks[current]=[]
  if current is not None:blocks[current].append(deepcopy(c))
 headings=[];mapping=json.loads(mapping_path.read_text()) if mapping_path.exists() else {}
 def add_heading(value,level=1,unnumbered=False):
  p=clean_p(center if unnumbered else major if level==1 else minor,value)
  pp=ppr(p)
  if level==1 or value=='3.3 Ошибки и резервная копия':child(pp,'pageBreakBefore',val='1')
  child(pp,'keepNext',val='1')
  anchor='sales_section_'+str(len(headings)+1);i=10000+len(headings)
  b=E.Element(W+'bookmarkStart');b.set(W+'id',str(i));b.set(W+'name',anchor);p.insert(0,b)
  b=E.SubElement(p,W+'bookmarkEnd');b.set(W+'id',str(i))
  rb.append(p);headings.append((value,level,anchor));return p
 # Relationship IDs and media names are unique in the reference package.
 rels=E.fromstring(base['word/_rels/document.xml.rels']);oldrels=list(rels)
 for c in oldrels:
  if c.get('Type','').endswith(('/image','/hyperlink')):rels.remove(c)
 ownrels=E.fromstring(own['word/_rels/document.xml.rels']);ridmap={};newmedia={}
 for i,rel in enumerate(ownrels):
  if not rel.get('Type','').endswith(('/image','/hyperlink')):continue
  rr=deepcopy(rel);rid='rIdSales'+str(i);ridmap[rel.get('Id')]=rid;rr.set('Id',rid)
  if rr.get('Type').endswith('/image'):
   path=rr.get('Target');name='sales-'+Path(path).name;rr.set('Target','media/'+name);newmedia['word/media/'+name]=own['word/'+path]
  rels.append(rr)
 def adjust_refs(value):
  value=re.sub(r'(Рисунок\s*|рисунке\s*|рисунок\s*)3\.',r'\g<1>2.',value)
  value=re.sub(r'(Рисунок\s*|рисунке\s*|рисунок\s*)5\.',r'\g<1>4.',value)
  value=re.sub(r'(Рисунок\s*|рисунке\s*|рисунок\s*)6\.',r'\g<1>5.',value)
  tablemap={'2.1':'1.1','2.2':'1.2','3.1':'2.1','4.1':'3.1','5.1':'4.1','6.1':'5.1','6.2':'5.2','6.3':'5.3'}
  value=re.sub(r'((?:Таблица|таблице|таблицы)\s*)([2-6]\.\d+)',lambda m:m[1]+tablemap.get(m[2],m[2]),value)
  value=value.replace('разделе 6','разделе 5')
  value=re.sub(r'(раздел(?:ы|ах|е)?\s*)([3-6]\.\d+(?:\s*,\s*[3-6]\.\d+)*)',lambda m:m[1]+re.sub(r'([3-6])(?=\.)',lambda n:str(int(n[1])-1),m[2]),value)
  value=value.replace('граница меню; раздел 5','граница меню; раздел 4')
  if value.startswith('Приоритет имеют требования ТЗ 2026.'):
   value='Приоритет имеют требования ТЗ 2026. Оформление титульного листа, задания, текста и порядка разделов выполнено по предоставленному образцу отчёта. В п. 1.2 исходного ТЗ упомянут раздел 10, отсутствующий в предоставленном документе; использованные источники перечислены явно. Порядок учёта полного листинга в рекомендуемом объёме следует уточнить у руководителя.'
  return value
 def append(c,listing=False):
  c=deepcopy(c)
  # Remove old anchors/section transitions; section geometry belongs to the reference.
  for node in c.xpath('.//w:bookmarkStart|.//w:bookmarkEnd|.//w:sectPr',namespaces=NS):node.getparent().remove(node)
  if c.tag==W+'sectPr':return
  if c.tag==W+'tbl':
   pr=c.find(W+'tblPr')
   if pr is not None:c.remove(pr)
   tp=deepcopy(rb.find(W+'tbl').find(W+'tblPr'));c.insert(0,tp)
   child(tp,'tblW',w='9355',type='dxa');child(tp,'jc',val='center')
   for e in tp.findall(W+'tblLayout'):tp.remove(e)
   child(tp,'tblLayout',type='fixed')
   borders=child(tp,'tblBorders')
   for edge in ['top','left','bottom','right','insideH','insideV']:child(borders,edge,val='single',sz='4',color='000000')
   grid=c.find(W+'tblGrid');vals=[int(x.get(W+'w')) for x in grid];scale=9355/sum(vals)
   for x,val in zip(grid,vals):x.set(W+'w',str(round(val*scale)))
   for i,row in enumerate(c.findall(W+'tr')):
    trp=row.find(W+'trPr')
    if trp is None:trp=E.Element(W+'trPr');row.insert(0,trp)
    child(trp,'cantSplit',val='1')
    if i==0:child(trp,'tblHeader',val='1')
    for cell in row.findall(W+'tc'):
     cp=cell.find(W+'tcPr')
     for shade in cp.findall(W+'shd')+cp.findall(W+'tcBorders'):cp.remove(shade)
     width=cp.find(W+'tcW')
     if width is not None:width.set(W+'w',str(round(int(width.get(W+'w'))*scale)))
     for p in cell.findall(W+'p'):
      val=adjust_refs(text(p));np=clean_p(regular,val);pp=ppr(np);child(pp,'ind',firstLine='0',left='0',right='0');child(pp,'spacing',line='240',lineRule='auto',after='0',before='0');child(pp,'jc',val='left');font(np,12,bold=i==0)
      if i==0:child(pp,'keepNext',val='1')
      cell.replace(p,np)
   rb.append(c);return
  if c.tag!=W+'p':return
  value=text(c)
  if c.xpath('.//w:drawing',namespaces=NS):
   pp=ppr(c);pp.clear()
   for el in deepcopy(image_proto.find(W+'pPr')) if image_proto.find(W+'pPr') is not None else []:pp.append(el)
   child(pp,'jc',val='center');child(pp,'ind',firstLine='0',left='0',right='0');child(pp,'keepNext',val='1')
   # Scale every extent, including DrawingML picture extents.
   extent=c.find('.//wp:extent',NS)
   if extent is not None:
    ratio=min(1,5940000/int(extent.get('cx')))
    for e in c.xpath('.//wp:extent|.//a:xfrm/a:ext',namespaces=NS):
     for attr in ['cx','cy']:e.set(attr,str(round(int(e.get(attr))*ratio)))
   for e in c.xpath('.//*[@r:embed]',namespaces=NS):e.set(R+'embed',ridmap[e.get(R+'embed')])
   rb.append(c);return
  if not value.strip():return
  if listing:
   for line in wrapped_code(value):
    np=clean_p(code,line);font(np,10);child(ppr(np),'keepNext',val='0');child(ppr(np),'jc',val='left');rb.append(np)
   return
  iscap=bool(re.match(r'(Рисунок|Таблица|Продолжение таблицы)',value))
  np=clean_p(caption if iscap else regular,adjust_refs(value));font(np,12)
  if value.startswith(('Таблица','Продолжение таблицы')):child(ppr(np),'jc',val='left');child(ppr(np),'ind',firstLine='0',left='0',right='0');child(ppr(np),'keepNext',val='1')
  elif value.startswith('Рисунок'):child(ppr(np),'jc',val='center');child(ppr(np),'ind',firstLine='0',left='0',right='0')
  if value.startswith('Продолжение таблицы'):child(ppr(np),'pageBreakBefore',val='1')
  # Keep equations centered and command snippets distinct without changing their text.
  elif value.startswith(('S =','R =','cmake ','ctest ','./build/')):child(ppr(np),'jc',val='center' if value.startswith(('S =','R =')) else 'left');child(ppr(np),'ind',firstLine='0')
  rb.append(np)
 def section_content(key,prefix=None,skip=False):
  seq=blocks[key]
  for c in seq[1:] if skip else seq:
   st=c.find('w:pPr/w:pStyle',NS)
   if st is not None and st.get(W+'val')=='Heading2':
    val=text(c)
    if prefix:val=re.sub(r'^\d+\.',prefix+'.',val)
    add_heading(val,2)
   elif c.tag!=W+'sectPr':append(c)
 add_heading('ВВЕДЕНИЕ',unnumbered=True);section_content('ВВЕДЕНИЕ',skip=True)
 add_heading('1. Постановка задачи')
 # Task information first, technical specification integrated as in the sample.
 task=blocks['2 Постановка задачи'];splits=[];part=[]
 for c in task[1:]:
  st=c.find('w:pPr/w:pStyle',NS)
  if st is not None and st.get(W+'val')=='Heading2':
   if part:splits.append(part)
   part=[c]
  else:part.append(c)
 if part:splits.append(part)
 add_heading('1.1 Характеристика задачи',2)
 for c in splits[0][1:]:append(c)
 add_heading('1.2 Техническое задание',2)
 for c in blocks['1 Техническое задание'][1:]:
  st=c.find('w:pPr/w:pStyle',NS)
  if st is not None and st.get(W+'val')=='Heading2':
   title=re.sub(r'^1\.(\d+)',r'1.2.\1',text(c));p=clean_p(regular,title);font(p,12);child(ppr(p),'keepNext',val='1');rb.append(p)
  else:append(c)
 for i,part in enumerate(splits[1:],3):
  value=re.sub(r'^2\.\d+',f'1.{i}',text(part[0]));add_heading(value,2)
  for c in part[1:]:append(c)
 for old,new,prefix in [('3 Алгоритм решения','2. Алгоритм решения','2'),('4 Руководство пользователя','3. Руководство пользователя','3'),('5 Руководство системного программиста','4. Руководство системного программиста','4'),('6 Контрольный пример и испытания','5. Контрольный пример','5')]:
  add_heading(new);section_content(old,prefix,skip=True)
 for key in ['СПИСОК ИСПОЛЬЗОВАННЫХ ИСТОЧНИКОВ','ЗАКЛЮЧЕНИЕ']:
  add_heading(key,unnumbered=True);section_content(key,skip=True)
 add_heading('ПРИЛОЖЕНИЕ. ЛИСТИНГ ПРОГРАММЫ',unnumbered=True)
 append(clean_p(regular,'Ссылка на GitHub: https://github.com/kencnbbbbb/Kursach'))
 for c in blocks['ПРИЛОЖЕНИЕ А'][1:]:
  if text(c)=='Текст программы':continue
  append(c,listing=not text(c).startswith('Ниже приведены'))
 rb.append(section2)
 # Keep reference's TOC paragraph styles and tab leaders, update its semantic entries.
 for i,(title,level,anchor) in enumerate(headings):
  p=clean_p(toc_entry if level==1 else toc_sub,'');
  for c in list(p):
   if c.tag!=W+'pPr':p.remove(c)
  pp=ppr(p);child(pp,'spacing',line='240',lineRule='auto',before='0',after='0');child(pp,'ind',left='280' if level==2 else '0',firstLine='0')
  tabs=child(pp,'tabs')
  for x in list(tabs):tabs.remove(x)
  tab=E.SubElement(tabs,W+'tab');tab.set(W+'val','right');tab.set(W+'leader','dot');tab.set(W+'pos','9355')
  if i==0:
   rr=E.SubElement(p,W+'r');E.SubElement(rr,W+'fldChar').set(W+'fldCharType','begin')
   rr=E.SubElement(p,W+'r');tt=E.SubElement(rr,W+'instrText');tt.text=' TOC \\o "2-3" \\h \\z \\u '
   rr=E.SubElement(p,W+'r');E.SubElement(rr,W+'fldChar').set(W+'fldCharType','separate')
  link=E.SubElement(p,W+'hyperlink');link.set(W+'anchor',anchor);rr=E.SubElement(link,W+'r');add_text(rr,title)
  rr=E.SubElement(p,W+'r');E.SubElement(rr,W+'tab')
  field=E.SubElement(p,W+'fldSimple');field.set(W+'instr',' PAGEREF '+anchor+' \\h ');rr=E.SubElement(field,W+'r');add_text(rr,str(mapping.get(title,5)))
  if i==len(headings)-1:rr=E.SubElement(p,W+'r');E.SubElement(rr,W+'fldChar').set(W+'fldCharType','end')
  font(p,11);tc.append(p)
 settings=E.fromstring(base['word/settings.xml']);child(settings,'updateFields',val='true')
 core=E.fromstring(base['docProps/core.xml'])
 for c in list(core):core.remove(c)
 E.SubElement(core,'{http://purl.org/dc/elements/1.1/}creator').text='Беляков Максим'
 E.SubElement(core,'{http://purl.org/dc/elements/1.1/}title').text=TITLE
 E.SubElement(core,'{http://schemas.openxmlformats.org/package/2006/metadata/core-properties}lastModifiedBy').text='Беляков Максим'
 ctype=E.fromstring(base['[Content_Types].xml']);cns='{http://schemas.openxmlformats.org/package/2006/content-types}'
 if not any(x.get('Extension')=='png' for x in ctype):E.SubElement(ctype,cns+'Default',Extension='png',ContentType='image/png')
 changed={'word/document.xml':serialize(ref),'word/_rels/document.xml.rels':serialize(rels),'word/settings.xml':serialize(settings),'docProps/core.xml':serialize(core),'[Content_Types].xml':serialize(ctype)}
 # App properties from current report contain no other student's editing statistics.
 changed['docProps/app.xml']=own['docProps/app.xml']
 with zipfile.ZipFile(output,'w',zipfile.ZIP_DEFLATED) as z:
  for n,data in base.items():
   if n.startswith('word/media/'):continue
   z.writestr(n,changed.get(n,data))
  for n,data in newmedia.items():z.writestr(n,data)
 info={'reference_sha256':hashlib.sha256(reference.read_bytes()).hexdigest(),'headings':[x[0] for x in headings],'images':len(newmedia),'preserved_parts':[n for n in base if n not in changed and not n.startswith('word/media/')]}
 (ROOT/'.local/report-template').mkdir(parents=True,exist_ok=True)
 (ROOT/'.local/report-template/build-info.json').write_text(json.dumps(info,ensure_ascii=False,indent=2)+'\n')
 print(json.dumps({'headings':len(headings),'images':len(newmedia),'output':str(output)},ensure_ascii=False))

if __name__=='__main__':
 ap=argparse.ArgumentParser();ap.add_argument('--reference',type=Path,required=True);ap.add_argument('--content',type=Path,required=True);ap.add_argument('--output',type=Path,default=ROOT/'Документация/Курсовая работа.docx');ap.add_argument('--toc-map',type=Path,default=ROOT/'tools/toc-reference-pages.json');a=ap.parse_args();build(a.reference,a.content,a.output,a.toc_map)
