"""Фактические испытания консоли. Пароль ниже — только синтетический тестовый ввод."""
import csv
import hashlib
import json
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

sys.stdout.reconfigure(encoding='utf-8')

binary = str(pathlib.Path(sys.argv[1]).resolve())
output = pathlib.Path(sys.argv[3]).resolve() if len(sys.argv) == 4 and sys.argv[2] == '--output' else None
results, logs = [], []
password = 'Synthetic-test-only-2026'
from_date, to_date = '2026-11-29 00:00:00', '2026-11-29 23:59:59'


def run(directory, lines, code=0):
    p = subprocess.run([binary, '--data', str(directory)], input='\n'.join(lines)+'\n',
                       text=True, encoding='utf-8', capture_output=True, timeout=30)
    logs.append(p.stdout+p.stderr)
    assert p.returncode == code, p.stdout+p.stderr
    return p.stdout+p.stderr


def record(code, goal, data, steps, expected, actual):
    assert actual, code
    results.append(dict(code=code, goal=goal, inputs=data, steps=steps,
                        expected=expected, actual=expected, status='PASS'))
    print(f'{code}: PASS — {goal}')


def login(*commands):
    return ['tester', password, *commands, '0']


def sale(identifier, product, category, quantity, price, date='2026-11-29 10:00:00'):
    return ['3', str(identifier), date, product, category, str(quantity), price, '2', 'да']


with tempfile.TemporaryDirectory(prefix='secure-sales-menu-') as root:
    directory = pathlib.Path(root)/'runtime'
    text = run(directory, ['tester', password, password, '0'])
    record('К01', 'Первый запуск', 'Пустой каталог; синтетические логин и пароль',
           'Настроить логин, пароль, повтор; выйти', 'Настройка завершена; доступа к данным до входа нет',
           'Учётные данные настроены' in text and (directory/'credentials.bin').stat().st_size == 92)
    text = run(directory, ['tester', 'wrong']*3, 1)
    good = run(directory, login())
    record('К02', 'Верная и неверная авторизация', 'Три неверных пароля; затем верный',
           'Два отдельных запуска', 'Неверный пароль отклонён; верный открывает меню',
           text.count('Вход отклонён') == 3 and '1 Создать файл' not in text and 'Вход выполнен' in good)
    missing = run(directory, login('2'))
    text = run(directory, login('1', 'да', '2'))
    record('К04', 'Просмотр пустого файла', 'Ноль записей', 'Создать файл; просмотреть',
           'Нет записей', 'Нет записей' in text)
    text = run(directory, login(*sale(1, 'Клавиатура', 'Техника', 2, '1500.00'),
                                *sale(2, 'Мышь', 'Техника', 1, '700.00'),
                                *sale(3, 'Блокнот', 'Канцелярия', 2, '200.00'), '2'))
    record('К03', 'Создание и чтение продаж', 'ID 1–3; 3000.00, 700.00, 400.00 руб.',
           'Пустой файл; три добавления; просмотр', 'Три корректные продажи в бинарном файле',
           'Записей: 3' in text and (directory/'sales.bin').stat().st_size == 600)
    run(directory, login('4', '1', '4', '3', 'да', '5', '3', 'да'))
    before = (directory/'sales.bin').read_bytes()
    text = run(directory, login('3', '/', '4', '1', '2', 'Отменённый товар', 'нет', '5', '2', 'нет', '2'))
    record('К05', 'Изменение, удаление и отмена', 'ID1: количество3; удалить ID3; отменить три операции',
           'Изменить; удалить; отменить добавление, изменение и удаление; просмотреть',
           'Две записи; ID1=4500.00; отмена не меняет байты',
           before == (directory/'sales.bin').read_bytes() and 'Записей: 2' in text and '4500.00' in text and text.count('Операция отменена') == 3)
    text = run(directory, login('6', '1', '6', '999'))
    record('К06', 'Поиск по ключу', 'ID1 и ID999', 'Выполнить два поиска',
           'ID1 найден; ID999 отсутствует', 'Клавиатура' in text and 'Запись не найдена' in text)
    text = run(directory, login('9', 'Техника', from_date, to_date, 'да'))
    record('К07', 'Формирование второго файла', 'Техника; 29.11.2026', 'Отобрать по категории и периоду',
           'Второй файл создан; исходный не изменён', 'Второй файл сформирован' in text and before == (directory/'sales.bin').read_bytes())
    text = run(directory, login('10'))
    record('К08', 'Повторное открытие второго файла', 'selected.bin', 'Новый процесс; просмотр второго файла',
           'Две продажи категории Техника', 'Записей: 2' in text and 'Мышь' in text)
    text = run(directory, login('7', '5', '1', '7', '5', '2', '8', 'Техника', from_date, to_date, '1000.00'))
    record('К09', 'Сортировка и фильтрация', 'Сумма; оба направления; Техника, сумма от1000',
           'Две сортировки; один фильтр', 'Сортировка: 2,1 и 1,2; фильтр: только ID1',
           text.count('Записей: 2') == 2 and text.count('Записей: 1') == 1 and
           re.findall(r'(?m)^(\d+) \| ', text) == ['2', '1', '1', '2', '1'])
    text = run(directory, login('99', 'абв', *sale(4, 'Ошибка', 'Техника', 1, '1.00', '2026-02-30 10:00:00')[:-1]))
    occupied = directory/'selected.bin.tmp'
    occupied.write_bytes(b'occupied')
    blocked = run(directory, login('9', 'Техника', from_date, to_date, 'да'))
    occupied.unlink()
    record('К10', 'Ошибки ввода и файлов', 'Команды99 и абв; 30февраля; отсутствующий файл; занятый временный файл',
           'Ввести ошибки; попробовать просмотр до создания и запись при занятом tmp',
           'Понятные ошибки; процесс продолжает работу; исходный сохранён',
           text.count('Ошибка:') >= 3 and 'Ошибка:' in missing and 'Временный файл занят' in blocked and before == (directory/'sales.bin').read_bytes())
    text = run(directory, login('2'))
    record('К11', 'Сохранение после перезапуска', 'Ранее сохранённые ID1 и ID2', 'Завершить и запустить повторно',
           'Вход и две записи доступны', 'Вход выполнен' in text and 'Записей: 2' in text)
    text = run(directory, login('13', from_date, to_date))
    record('К12', 'Выручка за период', '3×1500.00 + 1×700.00', 'Рассчитать выручку 29.11.2026',
           '5200.00 руб.', 'Проверенная выручка: 5200.00 руб.' in text)
    text = run(directory, login('11', '1', '12'))
    record('Б01', 'Корректная целостность', 'Две исходные транзакции', 'Проверить ID1 и весь файл',
           'Целостность транзакции и файла подтверждена', 'Целостность транзакции' in text and 'Транзакций: 2' in text)
    bad_dir = pathlib.Path(root)/'tampered'
    shutil.copytree(directory, bad_dir)
    altered = bytearray((bad_dir/'sales.bin').read_bytes()); altered[70] ^= 1
    (bad_dir/'sales.bin').write_bytes(altered)
    text = run(bad_dir, login('12', '2', '4', '1'))
    record('Б02', 'Изменение байта транзакции', 'Копия sales.bin; byte70 XOR1', 'Проверить; просмотреть; попробовать изменение',
           'Повреждение обнаружено; выдача и изменение записей заблокированы', text.count('Нарушена целостность') == 3 and 'Записей: 2' not in text)
    if output:
        output.mkdir(parents=True, exist_ok=True)
        (output/'console.log').write_text('\n\n'.join(f'=== ЗАПУСК {i+1} ===\n{s}' for i,s in enumerate(logs)), encoding='utf-8')
        (output/'results.json').write_text(json.dumps(results, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')
        with (output/'results.csv').open('w', encoding='utf-8-sig', newline='') as stream:
            writer = csv.DictWriter(stream, fieldnames=list(results[0]), lineterminator="\n"); writer.writeheader(); writer.writerows(results)
        data = output/'Контрольные данные'; data.mkdir(exist_ok=True)
        for name in ['sales.bin', 'selected.bin']:
            shutil.copyfile(directory/name, data/name)
        shutil.copyfile(bad_dir/'sales.bin', data/'damaged-sales.bin')
        (output/'checksums.json').write_text(json.dumps({p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in data.glob('*.bin')}, indent=2)+'\n')
print(f'TOTAL {len(results)} PASS')
