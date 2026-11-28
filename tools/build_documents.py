"""Сборка индивидуального ТЗ, пояснительной записки и иллюстраций (python-docx, Pillow)."""
from pathlib import Path
import json
import math
import re
from xml.sax.saxutils import escape
from PIL import Image, ImageDraw, ImageFont
from docx import Document
from docx.shared import Mm, Pt, RGBColor
from docx.enum.text import WD_ALIGN_PARAGRAPH, WD_BREAK
from docx.enum.section import WD_SECTION_START
from docx.oxml import OxmlElement
from docx.oxml.ns import qn

ROOT = Path(__file__).resolve().parents[1]
DOC = ROOT/'Документация'
FIG = DOC/'Схемы'
QA = ROOT/'.local/qa'
TITLE = 'Разработка защищенной информационной системы учета продаж с функциями контроля целостности транзакций'
FONT_DIR = Path('/System/Library/Fonts/Supplemental')
# На другой ОС можно передать каталог TrueType через переменную SALES_FONT_DIR.
import os
FONT_DIR = Path(os.environ.get('SALES_FONT_DIR', str(FONT_DIR)))
font_file = FONT_DIR/'Arial.ttf'
mono_file = FONT_DIR/'Courier New.ttf'


def wrapped(draw, text, font, width):
    lines=[]
    for paragraph in text.split('\n'):
        line=''
        for word in paragraph.split():
            candidate=(line+' '+word).strip()
            if draw.textbbox((0,0), candidate, font=font)[2] > width and line:
                lines.append(line); line=word
            else: line=candidate
        lines.append(line)
    return lines


def flow(name, title, nodes):
    """Одновременно сохраняет редактируемый SVG и растровое изображение схемы."""
    FIG.mkdir(parents=True, exist_ok=True)
    width=1400; height=150+len(nodes)*165
    im=Image.new('RGB',(width,height),'white'); draw=ImageDraw.Draw(im)
    font=ImageFont.truetype(str(font_file),28)
    small=ImageFont.truetype(str(font_file),25)
    svg=[f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}">',
         '<defs><marker id="arrow" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="8" markerHeight="8" orient="auto-start-reverse"><path d="M 0 0 L 10 5 L 0 10 z"/></marker></defs>']
    def label(text,cx,cy,maxw=550,face=font):
        lines=wrapped(draw,text,face,maxw); step=36
        for i,line in enumerate(lines):
            yy=cy+(i-(len(lines)-1)/2)*step
            draw.text((cx,yy),line,fill='black',font=face,anchor='mm')
            svg.append(f'<text x="{cx}" y="{yy+9}" text-anchor="middle" font-family="Arial" font-size="{face.size}">{escape(line)}</text>')
    def arrow(x1,y1,x2,y2):
        draw.line((x1,y1,x2,y2),fill='black',width=3)
        a=math.atan2(y2-y1,x2-x1)
        points=[(x2,y2),(x2-15*math.cos(a-.4),y2-15*math.sin(a-.4)),(x2-15*math.cos(a+.4),y2-15*math.sin(a+.4))]
        draw.polygon(points,fill='black')
        svg.append(f'<path d="M{x1},{y1} L{x2},{y2}" stroke="black" stroke-width="3" fill="none" marker-end="url(#arrow)"/>')
    label(title,700,45,1250)
    for i,(shape,text) in enumerate(nodes):
        x1,x2=150,790;cy=150+i*165;y1,y2=cy-50,cy+50
        if shape=='decision':
            points=[(470,y1-10),(x2,cy),(470,y2+10),(x1,cy)]
            draw.polygon(points,outline='black',width=3)
            svg.append('<polygon points="'+' '.join(f'{x},{y}' for x,y in points)+'" fill="white" stroke="black" stroke-width="3"/>')
            arrow(x2,cy,990,cy);label('нет',875,cy-25,150,small)
            draw.rectangle((1000,cy-45,1370,cy+45),outline='black',width=3)
            svg.append(f'<rect x="1000" y="{cy-45}" width="370" height="90" fill="white" stroke="black" stroke-width="3"/>')
            label('Отклонить операцию\nВернуть управление',1185,cy,350,small)
            label('да',510,cy+83,90,small)
        elif shape=='terminal':
            draw.rounded_rectangle((x1,y1,x2,y2),radius=45,outline='black',width=3)
            svg.append(f'<rect x="{x1}" y="{y1}" width="640" height="100" rx="45" fill="white" stroke="black" stroke-width="3"/>')
        elif shape=='io':
            pts=[(x1+35,y1),(x2,y1),(x2-35,y2),(x1,y2)]
            draw.polygon(pts,outline='black',width=3)
            svg.append('<polygon points="'+' '.join(f'{x},{y}' for x,y in pts)+'" fill="white" stroke="black" stroke-width="3"/>')
        else:
            draw.rectangle((x1,y1,x2,y2),outline='black',width=3)
            svg.append(f'<rect x="{x1}" y="{y1}" width="640" height="100" fill="white" stroke="black" stroke-width="3"/>')
        label(text,470,cy,400 if shape=='decision' else 550,small if shape=='decision' else font)
        if i+1<len(nodes) and not (name=='01-general' and i==4):arrow(470,y2+(10 if shape=='decision' else 0),470,cy+115)
    if name=='01-general':
        draw.line([(150,810),(70,810),(70,645),(150,645)],fill='black',width=3)
        arrow(130,645,150,645)
        svg.append('<path d="M150,810 L70,810 L70,645 L150,645" fill="none" stroke="black" stroke-width="3" marker-end="url(#arrow)"/>')
        draw.line([(790,645),(930,645),(930,975),(790,975)],fill='black',width=3)
        arrow(810,975,790,975)
        svg.append('<path d="M790,645 L930,645 L930,975 L790,975" fill="none" stroke="black" stroke-width="3" marker-end="url(#arrow)"/>')
        label('0 / EOF',860,620,150,small)
        label('1–13',535,725,150,small)
    svg.append('</svg>')
    (FIG/f'{name}.svg').write_text('\n'.join(svg),encoding='utf-8')
    im.save(FIG/f'{name}.png')


def diagrams():
    plans={
      '01-general':('Общая схема работы',[('terminal','Начало'),('process','Блокировка каталога и настройка / вход'),('decision','Авторизация успешна?'),('io','Выбор команды меню'),('process','Выполнение операции; возврат в меню'),('terminal','Команда 0 или конец ввода: выход')]),
      '02-modules':('Вызовы и зависимости модулей',[('terminal','main → menu'),('process','menu → auth, sales, query'),('process','query → sales'),('process','sales → integrity'),('process','auth и integrity → crypto, storage'),('process','storage → validation; crypto → OpenSSL'),('terminal','Возврат управления вызывающему модулю')]),
      '03-auth':('Авторизация пользователя',[('terminal','Начало входа'),('io','Логин и пароль; чтение credentials.bin'),('decision','Формат и параметры допустимы?'),('process','PBKDF2; HMAC проверки логина'),('decision','Проверочное значение совпало?'),('process','Выработать отдельный ключ данных'),('terminal','Разрешить меню на время сеанса')]),
      '04-add':('Добавление продажи',[('terminal','Команда добавления'),('io','Ввод полей и подтверждение'),('decision','Поля и ID допустимы и уникальны?'),('process','Проверить исходный файл; подсчитать записи'),('process','Потоково записать старые и новую запись'),('process','HMAC; flush; fsync; замена файла'),('terminal','Сообщить об успешном добавлении')]),
      '05-change':('Изменение или удаление',[('terminal','Начало операции'),('io','ID; выбор поля; подтверждение'),('decision','Найдена целая запись и есть подтверждение?'),('process','Два прохода без массива записей'),('process','Изменить или пропустить выбранную запись'),('process','Подписать и безопасно заменить файл'),('terminal','Вернуться в меню')]),
      '06-integrity':('Проверка целостности',[('terminal','Открыть бинарный файл'),('decision','Заголовок и длина корректны?'),('process','Для каждой записи проверить HMAC и поля'),('decision','Все HMAC записей совпали?'),('decision','HMAC всего файла совпал?'),('io','Выдать проверенные записи вторым проходом'),('terminal','Результат проверки')]),
      '07-files':('Обновление бинарного файла',[('terminal','Исходный sales.bin'),('process','Чтение и проверка; исходный сохраняется'),('process','Исключительно создать sales.bin.tmp'),('process','Записать заголовок, записи и HMAC'),('decision','Запись и синхронизация успешны?'),('process','Переименовать tmp; синхронизировать каталог'),('terminal','Новый sales.bin; при ошибке старый сохраняется')]),
      '08-revenue':('Выручка за выбранный период',[('terminal','Начало'),('io','Начало и конец периода'),('decision','Период корректен?'),('process','Проверить HMAC записей и всего файла'),('process','Последовательно отбирать записи периода'),('decision','Сумма не переполняется?'),('io','Показать сумму в рублях и копейках'),('terminal','Возврат в меню')])}
    for name,(title,nodes) in plans.items():flow(name,title,nodes)


def module_diagram():
    FIG.mkdir(parents=True,exist_ok=True)
    im=Image.new('RGB',(1400,1060),'white');dr=ImageDraw.Draw(im)
    f=ImageFont.truetype(str(font_file),32)
    svg=['<svg xmlns="http://www.w3.org/2000/svg" width="1400" height="1060"><defs><marker id="a" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" orient="auto"><path d="M0 0L10 5L0 10Z"/></marker></defs>']
    positions={'main':(700,75),'menu':(700,225),'auth':(220,405),'query':(700,405),'sales':(1180,405),'integrity':(1180,585),'storage':(220,785),'crypto':(700,785),'validation':(220,985),'OpenSSL':(700,985)}
    edges=[('main','menu'),('menu','auth'),('menu','query'),('menu','sales'),('query','sales'),('sales','integrity'),('auth','storage'),('auth','crypto'),('integrity','storage'),('integrity','crypto'),('storage','validation'),('crypto','OpenSSL')]
    for a,b in edges:
        x,y=positions[a];xx,yy=positions[b]
        if y==yy:x+=155;xx-=155
        else:y+=40;yy-=40
        dr.line((x,y,xx,yy),fill='black',width=3)
        ang=math.atan2(yy-y,xx-x);dr.polygon([(xx,yy),(xx-14*math.cos(ang-.4),yy-14*math.sin(ang-.4)),(xx-14*math.cos(ang+.4),yy-14*math.sin(ang+.4))],fill='black')
        svg.append(f'<path d="M{x},{y}L{xx},{yy}" stroke="black" stroke-width="3" marker-end="url(#a)"/>')
    for name,(x,y) in positions.items():
        dr.rectangle((x-155,y-40,x+155,y+40),fill='white',outline='black',width=3);dr.text((x,y),name,font=f,fill='black',anchor='mm')
        svg.append(f'<rect x="{x-155}" y="{y-40}" width="310" height="80" fill="white" stroke="black" stroke-width="3"/><text x="{x}" y="{y+11}" text-anchor="middle" font-family="Arial" font-size="32">{name}</text>')
    svg.append('</svg>');(FIG/'02-modules.svg').write_text('\n'.join(svg));im.save(FIG/'02-modules.png')


def new_document():
    d=Document();s=d.sections[0]
    s.page_width=Mm(210);s.page_height=Mm(297)
    s.left_margin=Mm(20);s.right_margin=Mm(10);s.top_margin=Mm(20);s.bottom_margin=Mm(20)
    s.footer_distance=Mm(10)
    for name in ['Normal','Title','Heading 1','Heading 2','Heading 3']:
        st=d.styles[name];st.font.name='Times New Roman';st.font.size=Pt(14);st.font.color.rgb=RGBColor(0,0,0)
        rpr=st.element.get_or_add_rPr()
        rf=rpr.find(qn('w:rFonts'))
        if rf is not None:
            for k in list(rf.attrib):
                if 'theme' in k.lower(): del rf.attrib[k]
            for k in ['ascii','hAnsi','eastAsia','cs']:rf.set(qn('w:'+k),'Times New Roman')
        for border in st.element.findall('.//'+qn('w:pBdr')):border.getparent().remove(border)
        st.paragraph_format.line_spacing=1.5
        st.paragraph_format.space_after=Pt(0);st.paragraph_format.space_before=Pt(0)
    n=d.styles['Normal'];n.paragraph_format.first_line_indent=Mm(15);n.paragraph_format.alignment=WD_ALIGN_PARAGRAPH.JUSTIFY
    n.paragraph_format.widow_control=True
    for name in ['Title','Heading 1','Heading 2','Heading 3']:
        st=d.styles[name];st.font.bold=name!='Title';st.paragraph_format.keep_with_next=True
        st.paragraph_format.space_after=Pt(14);st.paragraph_format.space_before=Pt(7)
    cp=d.core_properties;cp.author='Беляков Максим';cp.last_modified_by='Беляков Максим';cp.title=TITLE
    cp.comments='';cp.subject='Курсовая работа по дисциплине Программирование';cp.keywords=''
    settings=d.settings.element
    el=OxmlElement('w:updateFields');el.set(qn('w:val'),'true');settings.append(el)
    return d


def clean_text(text):
    text=str(text)
    text=re.sub(r'(?<=[а-яё])(?=\d)', ' ', text)
    text=re.sub(r'(?<=\d)(?=[а-яёА-ЯЁ])', ' ', text)
    text=re.sub(r'(ГОСТ|RFC|ID|OpenSSL|AppleClang|CMake|Visual Studio|НГТУ)(?=\d)', r'\1 ', text)
    return text


def para(d,text='',bold=False,size=None,center=False):
    p=d.add_paragraph();r=p.add_run(clean_text(text));r.bold=bold
    if size:r.font.size=Pt(size)
    if center:p.alignment=WD_ALIGN_PARAGRAPH.CENTER;p.paragraph_format.first_line_indent=Mm(0)
    return p


def heading(d,text,level=1,new=False):
    p=d.add_paragraph(text,f'Heading {level}')
    if new:p.paragraph_format.page_break_before=True
    if not re.match(r'\d',text):p.alignment=WD_ALIGN_PARAGRAPH.CENTER;p.paragraph_format.first_line_indent=Mm(0)
    return p


def table(d,caption,headers,rows,widths=None):
    split=8 if caption.startswith('Таблица 5.1') else 4 if caption.startswith('Таблица 1 —') else 0
    if split and len(rows)>split:
        table(d,caption+' ',headers,rows[:split],widths)
        last=d.paragraphs[-1]
        if not last.text:last._p.getparent().remove(last._p)
        index=len(d.paragraphs)
        number=caption.split(' —')[0].replace('Таблица ','')
        table(d,'Продолжение таблицы '+number,headers,rows[split:],widths)
        d.paragraphs[index].paragraph_format.page_break_before=True
        return
    p=para(d,caption,size=12);p.paragraph_format.first_line_indent=Mm(0);p.paragraph_format.keep_with_next=True
    t=d.add_table(rows=1,cols=len(headers));t.autofit=False
    if widths:
        for col,width in zip(t.columns,widths):col.width=Mm(width)
    for i,h in enumerate(headers):t.rows[0].cells[i].text=h
    for row in rows:
        cells=t.add_row().cells
        for i,v in enumerate(row):cells[i].text=clean_text(v)
    for ri,row in enumerate(t.rows):
        trpr=row._tr.get_or_add_trPr();cant=OxmlElement('w:cantSplit');trpr.append(cant)
        if ri==0:trpr.append(OxmlElement('w:tblHeader'))
        for ci,cell in enumerate(row.cells):
            if widths:cell.width=Mm(widths[ci])
            tcpr=cell._tc.get_or_add_tcPr();borders=OxmlElement('w:tcBorders')
            for side in ['top','left','bottom','right']:
                el=OxmlElement('w:'+side);el.set(qn('w:val'),'single');el.set(qn('w:sz'),'4');el.set(qn('w:color'),'D9D9D9');borders.append(el)
            tcpr.append(borders)
            if ri==0:
                shade=OxmlElement('w:shd');shade.set(qn('w:fill'),'E7E6E6');tcpr.append(shade)
            for p in cell.paragraphs:
                p.paragraph_format.first_line_indent=Mm(0);p.paragraph_format.line_spacing=1
                p.paragraph_format.space_after=Pt(4);p.paragraph_format.space_before=Pt(4)
                p.alignment=WD_ALIGN_PARAGRAPH.LEFT
                for r in p.runs:r.font.size=Pt(11);r.bold=ri==0
    para(d,'').paragraph_format.line_spacing=1


def figure(d,name,caption,width=170):
    p=d.add_paragraph();p.paragraph_format.first_line_indent=Mm(0);p.alignment=WD_ALIGN_PARAGRAPH.CENTER
    p.paragraph_format.keep_with_next=True
    p.add_run().add_picture(str(FIG/f'{name}.png'),width=Mm(width))
    p=para(d,caption,size=12,center=True);p.paragraph_format.space_after=Pt(10)


def footer(section):
    section.footer.is_linked_to_previous=False
    p=section.footer.paragraphs[0];p.alignment=WD_ALIGN_PARAGRAPH.CENTER
    p.paragraph_format.first_line_indent=Mm(0)
    r=p.add_run();r.font.size=Pt(12)
    f=OxmlElement('w:fldSimple');f.set(qn('w:instr'),'PAGE');r._r.addnext(f)


def cover(d,tz=False):
    para(d,'МИНИСТЕРСТВО НАУКИ И ВЫСШЕГО ОБРАЗОВАНИЯ РОССИЙСКОЙ ФЕДЕРАЦИИ',size=12,center=True)
    para(d,'ФЕДЕРАЛЬНОЕ ГОСУДАРСТВЕННОЕ БЮДЖЕТНОЕ\nОБРАЗОВАТЕЛЬНОЕ УЧРЕЖДЕНИЕ ВЫСШЕГО ОБРАЗОВАНИЯ',size=12,center=True)
    para(d,'«НОВОСИБИРСКИЙ ГОСУДАРСТВЕННЫЙ ТЕХНИЧЕСКИЙ УНИВЕРСИТЕТ»',size=12,center=True)
    para(d,'Кафедра «Защита информации»',center=True)
    para(d,'')
    if tz:
        para(d,'УТВЕРЖДАЮ',bold=True)
        para(d,'Должность __________________________',size=12)
        para(d,'Ф. И. О. ____________________________',size=12)
        para(d,'Подпись __________ Дата ____________',size=12)
    else:
        para(d,'');para(d,'')
    p=d.add_paragraph('ТЕХНИЧЕСКОЕ ЗАДАНИЕ' if tz else 'КУРСОВАЯ РАБОТА','Title')
    p.alignment=WD_ALIGN_PARAGRAPH.CENTER;p.paragraph_format.first_line_indent=Mm(0);p.runs[0].bold=True
    para(d,'по дисциплине «Программирование»',center=True)
    para(d,'на тему',center=True)
    para(d,'«'+TITLE+'»',bold=True,center=True)
    para(d,'')
    para(d,'Выполнил: Беляков Максим, группа АБ-522')
    para(d,'Отчество __________________ Факультет __________________',size=12)
    para(d,'Подпись студента _____________ Дата ___________________',size=12)
    para(d,'Проверил: Ф. И. О. _____________________________________',size=12)
    para(d,'Должность __________ Подпись __________ Дата __________',size=12)
    para(d,'');para(d,'Новосибирск 2026',center=True)


def technical_spec():
    d=new_document();cover(d,True)
    content=[
    ('1 Общие сведения',[
    ('1.1 Полное наименование и условное обозначение системы',f'Полное наименование: «{TITLE}». Условное обозначение программного средства — SecureSales. Система работает локально с бинарными файлами и рассчитана на одного пользователя.'),
    ('1.2 Основание для разработки','Основание — курсовая работа кафедры «Защита информации» НГТУ по дисциплине «Программирование», общее ТЗ 2026 года и методические указания А. Б. Архиповой 2021 года. Структура настоящего ТЗ соответствует разделам исходного задания. Даты выдачи и утверждения: __________________.'),
    ('1.3 Организация и разработчик','Разработчик: Беляков Максим, группа АБ-522. Отчество: __________________. Руководитель, должность: __________________. Согласование карточки варианта и технических средств оформляет руководитель.'),
    ('1.4 Плановые сроки выполнения работ','Начало: __________________. Окончание: __________________. Срок защиты: __________________. Календарные даты заполняются по утверждённому графику.')]),
    ('2 Цели и назначение создания автоматизированной системы',[
    ('2.1 Цели создания АС','Цель — вести продажи, сохранять их после перезапуска и обнаруживать изменение содержимого, состава и порядка записей в пределах модели угроз. Критерии достижения цели — проверки К01–К12 и Б01–Б02, модульные испытания и сборка из исходников.'),
    ('2.2 Назначение АС','Пользователь вводит продажи, просматривает их, изменяет, удаляет, ищет, сортирует, фильтрует и рассчитывает выручку. Доступ через меню разрешается после криптографической проверки пароля.')]),
    ('3 Характеристика объектов автоматизации',[
    ('','Объект — журнал продаж с уникальными идентификаторами транзакций. Рабочее место — персональный компьютер с локальной файловой системой, клавиатурой и экраном. Система предназначена для учебного учёта и демонстрации; внешние платёжные операции, обмен с кассой и СУБД не предусмотрены.')]),
    ('4 Требования к автоматизированной системе',[
    ('4.1 Требования к структуре АС в целом','Модули main, menu, model/validation, sales, query, storage, auth, crypto и integrity разделены на исходные и заголовочные файлы. Исключения передают ошибки в меню; вектор записей используется только для сортировки. Добавление, изменение, удаление, поиск, отбор и выручка выполняются последовательными проходами без массива исходных записей.'),
    ('4.2 Требования к функциям выполняемым АС','4.2.1 При запуске выводятся название, настройка или вход и русское меню. 4.2.2 Создаётся исходный пустой файл; записи вводятся командой добавления с проверкой каждого набора полей. 4.2.3 Исходный файл проверяется и выводится таблицей; пустой набор обозначается сообщением «Нет записей». Ошибки не заменяют исходный файл пустым.'),
    ('','4.2.4 Добавление, удаление и изменение отдельного поля сохраняют остальные записи. Изменение ключа запрещено. Требуется подтверждение «да»; ввод «/» отменяет операцию. 4.2.5 Ключ поиска — точное совпадение положительного 64-разрядного ID. 4.2.6 Во второй файл отбираются записи по категории и включительному диапазону дат; его просмотр выполняется отдельной командой.'),
    ('','4.2.7 Сортировка по ID, дате, товару, категории или сумме поддерживает два направления; исходный файл не изменяется. Фильтр задаёт категорию, период и минимальную сумму. 4.2.8 Прикладная операция — сумма целых транзакций периода с контролем переполнения. 4.2.9 Пароль хранится только в форме проверочного HMAC с параметрами PBKDF2. 4.2.10 Выход закрывает файлы и освобождает блокировку каталога.'),
    ('4.3 Требования к видам обеспечения АС','4.3.1 Денежные суммы вычисляются в копейках: сумма продажи равна количеству, умноженному на цену. 4.3.2 Поля и бинарный формат приведены в карточке варианта и пояснительной записке. 4.3.3 Интерфейс и документация — на русском языке, текстовые поля — UTF-8. 4.3.4 Выбраны C++17, CMake от 3.20, OpenSSL от 3.0; эти средства подлежат согласованию. Назначение OpenSSL — PBKDF2, HMAC, случайные байты и сравнение проверочных значений. Лицензия Apache 2.0 приложена.'),
    ('','4.3.5 Нужен компьютер с правами чтения и записи в выбранном каталоге. 4.3.6 Физические измерения не выполняются. 4.3.7 Пользователь запускает приложение, руководитель проверяет контрольный пример. 4.3.8 Используются ТЗ 2026, методичка 2021 и официальная документация OpenSSL/CMake; отдельного отраслевого регламента нет.'),
    ('4.4 Общие технические требования к АС','4.4.1 Достаточно навыков работы с консолью. 4.4.2 Вместимость ограничена 1000000 записей; норматив времени отклика не установлен. 4.4.3 Неверный ввод, неполные записи и ошибки файлов обрабатываются исключениями. 4.4.4 Специальных требований к безопасности оборудования нет. 4.4.5 Меню содержит форматы, подсказки, подтверждения и отмену. 4.4.6 Передача — комплект электронных файлов.'),
    ('','4.4.7 Резервная копия создаётся после штатного выхода копированием credentials.bin, sales.bin и selected.bin вместе. 4.4.8 До входа данные недоступны через программу; пароль в терминале скрыт; PBKDF2-HMAC-SHA-256 использует случайную соль 16 байт и 600000 итераций. Отдельный ключ HMAC данных получается из корневого ключа, остаётся в памяти сеанса и очищается при уничтожении объектов.'),
    ('','Каждая запись аутентифицируется HMAC-SHA-256; HMAC всего файла связывает заголовок, число, порядок и содержимое записей. При нарушении целостности чтение и изменение прекращаются. Не обеспечиваются шифрование, защита от администратора, отката полного снимка и активной подмены файлов во время сеанса; пароль допускает офлайн-перебор. Число попыток входа ограничено тремя на запуск, постоянной блокировки нет.'),
    ('','4.4.9 Обновление выполняется через исключительно создаваемый временный файл; после успешной записи выполняются flush, синхронизация и замена. На POSIX дополнительно синхронизируется каталог. При прерывании до замены исходный файл сохраняется; оставшийся tmp автоматически не принимается. 4.4.10 Формат и сообщения единообразны для всех операций.')]),
    ('5 Состав и содержание работ по созданию автоматизированной системы',[
    ('','Этапы: анализ задания; проектирование; реализация; испытания и исправления; оформление; сдача и защита. Результаты — карточка варианта, исходники, CMake, испытания, индивидуальное ТЗ и пояснительная записка. Сроки и подписи согласования заполняются руководителем в календарном плане.')]),
    ('6 Порядок разработки автоматизированной системы',[
    ('6.1 Организация разработки','Изменение требований требует согласования. Настоящая реализация использует предложенные поля, отбор по категории и периоду и расчёт выручки; утверждение индивидуального варианта настоящим документом не заменяется.'),
    ('6.2 Исходные документы и данные для разработки','ТЗ 2026 имеет приоритет над общими примерами методички 2021. Точная утверждённая тема в методичке не найдена; тема44 на с.71–72 используется только как близкий предметный пример. Исходные материалы не включаются в публичный репозиторий.'),
    ('6.3 Документы и материалы по этапам разработки','Публикации выполняются реальными коммитами в существующей ветке main репозитория Kursach. Публикуются код, тесты, вымышленные данные, схемы и созданная документация. Реальные учётные данные и результаты сборки в Git не включаются.'),
    ('6.4 Проверка и согласование документации','Руководитель проверяет карточку, выбор C++17/OpenSSL, условие второго файла, прикладную операцию, модель угроз и порядок учёта приложений в объёме20–40 страниц. Должность, подписи и даты не заполняются вымышленными сведениями.')]),
    ('7 Порядок контроля и приёмки автоматизированной системы',[
    ('7.1 Виды и методы испытаний','Модульные испытания проверяют кодек, даты, деньги, пароль, файловые операции, HMAC, перестановку, удаление и повреждение записей. Сквозные испытания запускают отдельные процессы консоли с заданным вводом. Контрольный пример начинается с пустого каталога.'),
    ('7.2 Состав контрольных проверок','К01 — настройка; К02 — вход; К03 — создание и заполнение; К04 — просмотр, включая пустой файл; К05 — добавление, изменение, удаление и отмена; К06 — поиск; К07 — второй файл; К08 — его просмотр; К09 — сортировка и фильтр; К10 — ошибки; К11 — повторный запуск; К12 — выручка. Б01 — целые данные; Б02 — контролируемая подмена байта. Для каждой проверки фиксируются цель, ввод, действия, ожидание, факт и статус.'),
    ('7.3 Условия приёмки','Требуются успешная сборка и демонстрация функций; отсутствие открытых паролей; соблюдение ограничений на массив; комплект документации и фактические результаты испытаний. Windows-сборка подготавливается инструкцией, но считается проверенной только после реального запуска в Windows. Подпись приёмки: __________________.')]),
    ('8 Требования к составу и содержанию работ по подготовке объекта автоматизации к вводу автоматизированной системы в действие',[
    ('','Установить компилятор C++17, CMake и OpenSSL3; собрать проект по README. Для тестов консоли установить Python3. Проверить возможность создания и переименования файлов в каталоге данных. Первый запуск настроит собственные учётные данные. Для демонстрации использовать вымышленные товары из контрольного примера.')]),
    ('9 Требования к документированию',[
    ('','Комплект включает индивидуальное ТЗ, пояснительную записку Word/PDF с листингом, исходники, CMake, лицензию OpenSSL, схемы, контрольные файлы и протоколы испытаний. Подписи и отсутствующие сведения заполняются вручную.')])]
    for title,subsections in content:
        heading(d,title,new=title.startswith('1 '))
        for subtitle,text in subsections:
            if subtitle:heading(d,subtitle,2)
            para(d,text)
        if title.startswith('5 '):
            table(d,'Таблица 1 — Состав и содержание работ',['Этап','Результат','Срок'],[('Анализ','Перечень требований','________'),('Проектирование','Структуры, алгоритмы, карточка','________'),('Разработка','Исходники и сборка','________'),('Испытания','Протоколы и исправления','________'),('Оформление','ТЗ и пояснительная записка','________'),('Сдача','Демонстрация и защита','________')],[48,100,32])
    heading(d,'Карточка индивидуального варианта')
    table(d,'Таблица 2 — Параметры варианта',['Параметр','Проектное решение'],[
      ('Тема',TITLE),('Разработчик','Беляков Максим, АБ-522; отчество __________________'),
      ('Руководитель и сроки','Ф. И. О. __________; начало __________; сдача __________'),
      ('Ключ','Уникальный положительный uint64 ID, точное числовое равенство'),
      ('Поля','ID; дата/время; товар; категория; количество; цена; сумма; оплата; HMAC'),
      ('Отбор','Категория (либо все) и включительный период времени'),
      ('Прикладная операция','Сумма продаж за период после проверки целостности'),
      ('Деньги','Целые копейки; цена1–100000000000; количество1–1000000'),
      ('Согласование','Язык/средства, поля, отбор, выручка, модель угроз, объём приложений'),
      ('Утверждение','Подпись руководителя __________________ Дата __________________')],[46,134])
    heading(d,'Приложение А',new=True);para(d,'Макеты пользовательского интерфейса',bold=True,center=True)
    mockups=[
      ('А.1 Вход в программу','4.2.1, 4.2.9; К01, К02',[
      ('Название','Защищённая система учёта продаж'),('Настройка','Новый логин: … Новый пароль: … Повтор пароля: …'),('Запрос','Логин: … Пароль: …'),('Неверные данные','Вход отклонён: неверные учётные данные или повреждён файл'),('Успех','Вход выполнен → меню'),('Повтор / выход','До 3 попыток; конец ввода завершает программу')]),
      ('А.2 Меню и просмотр исходного файла','4.2.1–4.2.3, 4.2.10; К03, К04, К10, К11',[
      ('Меню','1 создать; 2 просмотр; 3 добавить; 4 изменить; 5 удалить; 6 поиск; 7 сортировка; 8 фильтр; 9 второй файл; 10 его просмотр; 11/12 целостность; 13 выручка; 0 выход'),('Создание','Команда: 1 → Подтвердить: да → Исходный пустой файл создан'),('Просмотр','Команда: 2'),('Заголовки','ID | Дата и время | Товар | Категория | Кол-во | Цена, руб. | Сумма, руб. | Оплата'),('Строка','1 | 2026-11-29 10:00:00 | Клавиатура | Техника | 3 | 1500.00 | 4500.00 | карта'),('Неверная команда','Ошибка: Число вне допустимого диапазона'),('Выход','Команда: 0 → Работа завершена')]),
      ('А.3 Добавление изменение и удаление','4.2.2, 4.2.4; К03, К05, К10',[
      ('Поля','ID; дата YYYY-MM-DD HH:MM:SS; товар; категория; количество; цена рубли.копейки; оплата1–3'),('Выбор записи','ID (целое положительное): …'),('Выбор поля','1 дата; 2 товар; 3 категория; 4 количество; 5 цена; 6 оплата'),('Подтверждение','Подтвердить: да / другое — отмена'),('Ошибка','Ошибка: Недопустимые поля продажи или неверная итоговая сумма'),('Результат','Продажа добавлена / изменена / удалена'),('Отмена','Ввод / или отказ от подтверждения → Операция отменена')]),
      ('А.4 Поиск сортировка и фильтрация','4.2.5, 4.2.7; К06, К09',[
      ('Ключ','ID (целое положительное):1'),('Найдено','Строка продажи в формате таблицы'),('Нет совпадения','Запись не найдена'),('Сортировка','Поле1–5; направление1 возрастание / 2 убывание'),('Фильтр','Категория; начало; конец; минимальная сумма рубли.копейки'),('Вывод','Таблица и число записей; при отсутствии — Нет записей')]),
      ('А.5 Формирование и просмотр второго файла','4.2.6; К07, К08',[
      ('Команда','9 Второй файл'),('Условие','Категория Техника; 2026-11-29 00:00:00 … 23:59:59'),('Результат','Второй файл сформирован'),('Просмотр','10 Просмотр второго файла'),('Формат','Таблица продаж; те же поля и отдельный тип файла1')]),
      ('А.6 Прикладная обработка','4.2.8; К12',[
      ('Команда','13 Выручка за период'),('Ввод','Начало и конец YYYY-MM-DD HH:MM:SS'),('Результат','Проверенная выручка: 5200.00 руб.'),('Возврат','После результата снова выводится главное меню')]),
      ('А.7 Пустой набор и ошибки файлов','4.2.3, 4.4.9; К04, К10',[
      ('Пустой файл','Нет записей'),('Нет файла','Ошибка: Файл отсутствует, недоступен или является ссылкой'),('Чтение','Ошибка чтения: файл повреждён или неполон'),('Запись','Ошибка записи файла / Временный файл занят или недоступен'),('Действие','Операция прекращается; меню остаётся доступным; исходный не обнуляется')]),
      ('А.8 Контроль целостности','4.4.8; Б01, Б02',[
      ('Команды','11 отдельная транзакция; 12 весь файл'),('Успех','Целостность файла подтверждена. Транзакций: 2'),('Повреждение','Нарушена целостность транзакции № 1'),('Действие','Выдача данных и изменение повреждённого файла прекращаются')])]
    for idx,(title,ref,rows) in enumerate(mockups):
        if idx in [2,4,6]:d.add_page_break()
        para(d,'Связь с ТЗ '+ref,size=12)
        table(d,'Таблица '+title,['Элемент','Содержимое макета'],rows,[40,140])
    d.sections[0].different_first_page_header_footer=True
    footer(d.sections[0]);d.save(DOC/'Индивидуальное ТЗ.docx')


if __name__=='__main__':
    DOC.mkdir(exist_ok=True);QA.mkdir(parents=True,exist_ok=True)
    diagrams()
    module_diagram()
    technical_spec()
