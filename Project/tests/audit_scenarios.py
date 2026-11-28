"""Расширенные испытания процесса, файловых отказов и терминала на вымышленных данных."""
import json
import os
import pathlib
import re
import subprocess
import sys
import tempfile
import threading

sys.stdout.reconfigure(encoding='utf-8')
app, core = (str(pathlib.Path(x).resolve()) for x in sys.argv[1:3])
output = pathlib.Path(sys.argv[4]) if len(sys.argv) == 5 and sys.argv[3] == '--output' else None
results, logs = [], []
password = 'Synthetic-audit-only-2026'
start, end = '2026-01-01 00:00:00', '2026-12-31 23:59:59'


def record(name, details, status='PASS'):
    results.append(dict(name=name, status=status, actual=details))
    print(f'{status} {name}: {details}')


def run(directory, lines, expected=0):
    p = subprocess.run([app, '--data', str(directory)], input='\n'.join(lines)+'\n',
                       text=True, encoding='utf-8', capture_output=True, timeout=20)
    logs.append(p.stdout+p.stderr)
    if p.returncode != expected:
        raise AssertionError(f'Exit {p.returncode}, expected {expected}: {p.stdout}{p.stderr}')
    return p.stdout+p.stderr


def commands(*items):
    return ['auditor', password, *items, '0']


def fields(identifier=1, name='Исходный товар', category='Техника', quantity='2', price='1500.00', date='2026-11-29 10:00:00', payment='2'):
    return [str(identifier), date, name, category, quantity, price, payment]


def ids(text):
    return re.findall(r'(?m)^(\d+) \| ', text)


with tempfile.TemporaryDirectory(prefix='sales-process-audit-') as root:
    root = pathlib.Path(root)
    directory = root/'Каталог с пробелами 🧪'
    run(directory, ['auditor', password, password, '0'])
    text = run(directory, commands('1', 'да', '3', *fields(), 'да', '2'))
    assert ids(text) == ['1'] and (directory/'credentials.bin').is_file()
    record('unicode_directory', 'Настройка, повторный вход, добавление и чтение в каталоге с кириллицей, пробелами и emoji')
    edits = ['4', '1', '1', '2026-11-28 12:34:56', 'да', '4', '1', '2', 'Изменённый товар', 'да',
             '4', '1', '3', 'Новая категория', 'да', '4', '1', '4', '3', 'да',
             '4', '1', '5', '123.45', 'да', '4', '1', '6', '3', 'да', '2']
    text = run(directory, commands(*edits))
    row = '1 | 2026-11-28 12:34:56 | Изменённый товар | Новая категория | 3 | 123.45 | 370.35 | перевод'
    assert row in text and text.count('Продажа изменена') == 6
    record('all_edit_fields', row)
    original = (directory/'sales.bin').read_bytes()
    valid = fields(2)
    for i in range(8):
        text = run(directory, commands('3', *valid[:i], '/'))
        assert 'Операция отменена' in text and (directory/'sales.bin').read_bytes() == original
    record('cancel_every_add_prompt', 'Все 8 точек отмены сохраняют исходный файл побайтно')
    for command in [('4', '1', '/'), ('4', '1', '2', '/'), ('4', '1', '5', '10.00', '/'), ('5', '1', '/')]:
        text = run(directory, commands(*command))
        assert 'Операция отменена' in text and (directory/'sales.bin').read_bytes() == original
    record('cancel_edit_delete', 'Отмена выбора поля, значения, подтверждения изменения и удаления сохраняет байты')
    text = run(directory, commands('x'*513))
    assert 'Слишком длинный ввод' in text and 'Работа завершена' in text
    record('oversized_input', '513-байтовая строка отклонена, следующая команда 0 обработана')
    invalid = [fields(0), fields(2, quantity='0'), fields(2, quantity='1000001')[:5],
               fields(2, price='0.00'), fields(2, price='1000000000.01')[:6],
               fields(2, payment='4'), fields(2, date='2100-02-29 00:00:00'), fields(2, name='Я'*32)]
    for values in invalid:
        text = run(directory, commands('3', *values))
        assert 'Ошибка:' in text and (directory/'sales.bin').read_bytes() == original
    record('invalid_fields', 'Восемь недопустимых наборов отклонены; исходные байты сохранены')
    text = run(directory, commands('9', 'Отсутствует', start, end, 'да', '10'))
    assert (directory/'selected.bin').stat().st_size == 72 and 'Нет записей' in text
    record('empty_export', 'Пустой второй файл корректен, имеет 72 байта и повторно читается')
    second_before = (directory/'selected.bin').read_bytes()
    occupied = directory/'selected.bin.tmp'
    occupied.write_bytes(b'UNFINISHED')
    text = run(directory, commands('9', '', start, end, 'да'))
    assert 'Временный файл занят' in text and occupied.read_bytes() == b'UNFINISHED'
    assert (directory/'selected.bin').read_bytes() == second_before
    occupied.unlink()
    record('failed_export_preserves_both', 'Занятый tmp не изменил ни исходный, ни ранее созданный второй файл')
    credential = directory/'credentials.bin'
    credential.rename(directory/'saved-credentials.bin')
    text = run(directory, [], 1)
    assert 'Учётные данные утрачены' in text and not credential.exists()
    assert (directory/'sales.bin').read_bytes() == original
    (directory/'saved-credentials.bin').rename(credential)
    record('missing_credentials', 'Повторная настройка поверх существующих продаж запрещена')
    for extra in [b'\0', b'extra-data']:
        credential.write_bytes((directory/'credentials.bin').read_bytes()+extra)
        text = run(directory, ['auditor', password]*3, 1)
        assert '1 Создать файл' not in text
        credential.write_bytes(credential.read_bytes()[:-len(extra)])
    record('credential_trailing_bytes', 'Учётные данные с лишними байтами не допускают вход')
    for source in [b'', b'BAD', original[:-1], original+b'\0']:
        (directory/'sales.bin').write_bytes(source)
        text = run(directory, commands('2', '12', '13', start, end))
        assert 'Ошибка:' in text and 'Изменённый товар' not in text and 'Проверенная выручка:' not in text
        assert (directory/'sales.bin').read_bytes() == source
    (directory/'sales.bin').write_bytes(original)
    record('malformed_database_no_output', 'Пустой, короткий, усечённый и дополненный файл не выдают продаж или выручку')
    text = run(directory, ['auditor', password, '3', '2'])
    assert 'Ввод завершён' in text and (directory/'sales.bin').read_bytes() == original
    assert not (directory/'session.lock').exists()
    record('eof_during_operation', 'Конец ввода при добавлении сохраняет файл и освобождает блокировку')
    maximum = root/'password-boundaries'
    long_user, long_password = 'ю'*15+'x', 'P'*128
    run(maximum, [long_user, long_password, long_password, '0'])
    text = run(maximum, [long_user, long_password, '0'])
    assert 'Вход выполнен' in text
    record('credential_maximum_boundaries', 'Логин 31 байт UTF-8 и пароль 128 байт сохраняются и принимаются повторно')
    minimum = root/'password-minimum'
    run(minimum, ['u', 'P'*12, 'P'*12, '0'])
    assert 'Вход выполнен' in run(minimum, ['u', 'P'*12, '0'])
    record('credential_minimum_boundary', 'Пароль ровно 12 байт принимается при повторном входе')
    empty = root/'empty-stream'
    text = run(empty, [])
    assert 'Ввод завершён' in text and not (empty/'session.lock').exists()
    record('eof_at_first_setup', 'Пустой stdin корректно завершает первичную настройку')
    # Два реальных процесса: первый удерживает блокировку, второй обязан отказать.
    live = root/'concurrent'
    p = subprocess.Popen([app, '--data', str(live)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                         stderr=subprocess.STDOUT, text=True, encoding='utf-8')
    captured, ready = [], threading.Event()
    def collect():
        window = ''
        while True:
            char = p.stdout.read(1)
            if not char:
                return
            captured.append(char)
            window = (window+char)[-32:]
            if 'Команда:' in window:
                ready.set()
    reader = threading.Thread(target=collect, daemon=True)
    reader.start()
    try:
        p.stdin.write('auditor\n'+password+'\n'+password+'\n'); p.stdin.flush()
        assert ready.wait(15), 'First process did not reach menu'
        text = run(live, [], 1)
        assert 'Каталог данных занят' in text
        p.stdin.write('0\n');p.stdin.flush();p.stdin.close()
        assert p.wait(timeout=10) == 0
        reader.join(5)
        logs.append(''.join(captured))
        assert not (live/'session.lock').exists()
    finally:
        if p.poll() is None:
            p.kill();p.wait()
    record('two_process_lock', 'Второй реальный процесс отказал; штатный выход первого снял блокировку')
    crash = root/'crash.bin';crash.write_bytes(original)
    p = subprocess.run([core, '--crash-write', str(crash)], capture_output=True, timeout=10)
    assert p.returncode == 73 and crash.read_bytes() == original and crash.with_suffix('.bin.tmp').exists()
    record('abrupt_exit_before_replace', 'Принудительный _Exit(73) в середине записи оставил исходный снимок побайтно прежним')
    if os.name != 'nt':
        outside = root/'outside.bin';outside.write_bytes(b'OUTSIDE-MARKER')
        (directory/'selected.bin').unlink();(directory/'selected.bin').symlink_to(outside)
        text = run(directory, commands('9', '', start, end, 'да'))
        assert outside.read_bytes() == b'OUTSIDE-MARKER' and 'Символьная ссылка' in text
        record('symlink_output', 'Второй файл-ссылка не изменил внешний файл')
        # Настоящий псевдотерминал: пароль не должен эхо-повторяться.
        import pty
        import select
        import termios
        import time
        master, slave = pty.openpty()
        tty_dir = root/'tty'
        p = subprocess.Popen([app, '--data', str(tty_dir)], stdin=slave, stdout=slave, stderr=slave)
        os.close(slave)
        transcript = b''
        def until(marker):
            deadline = time.monotonic()+15
            global transcript
            while marker.encode() not in transcript:
                if time.monotonic()>deadline:
                    raise AssertionError('PTY prompt timeout')
                if select.select([master], [], [], .2)[0]:
                    transcript += os.read(master, 8192)
        try:
            until('Новый логин:');os.write(master, b'auditor\n')
            until('Новый пароль:');assert not termios.tcgetattr(master)[3] & termios.ECHO
            os.write(master, password.encode()+b'\n')
            until('Повтор пароля:');assert not termios.tcgetattr(master)[3] & termios.ECHO
            os.write(master, password.encode()+b'\n')
            until('Команда:');assert termios.tcgetattr(master)[3] & termios.ECHO
            assert password.encode() not in transcript
            os.write(master, b'0\n');assert p.wait(timeout=10) == 0
        finally:
            if p.poll() is None:
                p.kill();p.wait()
            os.close(master)
        record('terminal_password_echo', 'В реальном PTY пароль скрыт в обоих запросах; после входа ECHO восстановлен')
    else:
        record('symlink_and_posix_tty', 'POSIX-specific tests; Windows console requires separate interactive test', 'SKIP')

if output:
    output.mkdir(parents=True, exist_ok=True)
    (output/'audit-scenarios.json').write_text(json.dumps(results, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')
    (output/'audit-scenarios.log').write_text('\n\n'.join(f'=== RUN {i+1} ===\n{x}' for i,x in enumerate(logs)), encoding='utf-8')
print(f'TOTAL {sum(r["status"] == "PASS" for r in results)} PROCESS AUDIT PASS')
