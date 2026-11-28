#include "menu.hpp"
#include "auth.hpp"
#include "query.hpp"
#include <iostream>
#include <limits>
#include <openssl/crypto.h>
#include <stdexcept>
#include <utility>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

namespace sales {
struct Cancel{};
struct EndInput{};
static std::string input(const std::string& prompt,bool allowCancel=true) {
    std::cout<<prompt<<": "<<std::flush;
    std::string s; char c; bool overflow=false;
    while(std::cin.get(c)) {
        if(c=='\n')break;
        if(s.size()<512)s+=c;else overflow=true;
    }
    if(!std::cin && s.empty())throw EndInput{};
    if(!s.empty()&&s.back()=='\r')s.pop_back();
    if(overflow)throw std::runtime_error("Слишком длинный ввод (не более 512 байт)");
    if(allowCancel&&s=="/")throw Cancel{};
    return s;
}
class Password {
public:
    std::string text;
    ~Password(){if(!text.empty())OPENSSL_cleanse(text.data(),text.size());}
    explicit Password(const std::string& prompt) {
#ifdef _WIN32
        HANDLE h=GetStdHandle(STD_INPUT_HANDLE);DWORD mode=0;bool tty=GetConsoleMode(h,&mode)!=0;
        if(tty && !SetConsoleMode(h,mode & ~ENABLE_ECHO_INPUT))
            throw std::runtime_error("Не удалось отключить отображение пароля");
#else
        termios old{};bool tty=::isatty(STDIN_FILENO)!=0;
        if(tty){
            if(tcgetattr(STDIN_FILENO,&old)!=0)throw std::runtime_error("Не удалось прочитать настройки терминала");
            auto mode=old;mode.c_lflag&=static_cast<tcflag_t>(~ECHO);
            if(tcsetattr(STDIN_FILENO,TCSANOW,&mode)!=0)
                throw std::runtime_error("Не удалось отключить отображение пароля");
        }
#endif
        try{text=input(prompt,false);}catch(...){
#ifdef _WIN32
            if(tty)SetConsoleMode(h,mode);
#else
            if(tty)tcsetattr(STDIN_FILENO,TCSANOW,&old);
#endif
            throw;
        }
#ifdef _WIN32
        if(tty)SetConsoleMode(h,mode);
#else
        if(tty)tcsetattr(STDIN_FILENO,TCSANOW,&old);
#endif
        if(tty)std::cout<<'\n';
    }
};
static void row(const Sale& s) {
    std::cout<<s.id<<" | "<<s.timestamp<<" | "<<s.product<<" | "<<s.category<<" | "
             <<s.quantity<<" | "<<formatMoney(s.unitPrice)<<" | "<<formatMoney(s.total)
             <<" | "<<(s.payment==1?"наличные":s.payment==2?"карта":"перевод")<<'\n';
}
static void table(const std::function<void(const Sink&)>& query) {
    std::size_t count=0;
    std::cout<<"ID | Дата и время | Товар | Категория | Кол-во | Цена, руб. | Сумма, руб. | Оплата\n";
    query([&](const Sale& s){row(s);++count;});
    if(!count)std::cout<<"Нет записей\n";else std::cout<<"Записей: "<<count<<'\n';
}
static std::uint64_t idInput(){return number(input("ID (целое положительное)"),std::numeric_limits<std::uint64_t>::max());}
static bool confirm(){return input("Подтвердить: да / другое — отмена")=="да";}
static Sale newSale() {
    Sale s;s.id=idInput();s.timestamp=input("Дата YYYY-MM-DD HH:MM:SS");
    s.product=input("Товар (до 63 байт UTF-8)");s.category=input("Категория (до 31 байта UTF-8)");
    s.quantity=static_cast<std::uint32_t>(number(input("Количество 1–1000000"),MaxQuantity));
    s.unitPrice=money(input("Цена, рубли.копейки (до 1000000000.00)"));
    s.payment=static_cast<std::uint8_t>(number(input("Оплата: 1 наличные, 2 карта, 3 перевод"),3));
    s.total=s.unitPrice*s.quantity;validate(s);return s;
}
static std::pair<std::string,std::string> period() {
    auto from=input("Начало YYYY-MM-DD HH:MM:SS");auto to=input("Конец YYYY-MM-DD HH:MM:SS");
    checkPeriod(from,to);return {from,to};
}
static Secret authenticate(const std::filesystem::path& dir) {
    auto file=dir/"credentials.bin";
    if(!std::filesystem::exists(file)) {
        if(std::filesystem::exists(dir/"sales.bin")||std::filesystem::exists(dir/"selected.bin"))
            throw std::runtime_error("Учётные данные утрачены: восстановите их вместе с файлами продаж из резервной копии");
        std::cout<<"Первичная настройка. Пароль от 12 до 128 байт. Сохраните его: восстановления нет.\n";
        for(;;) {
            try {
                auto user=input("Новый логин",false);Password p("Новый пароль"),again("Повтор пароля");
                if(p.text!=again.text)throw std::runtime_error("Пароли не совпадают");
                auto key=setup(file,user,p.text);std::cout<<"Учётные данные настроены. Вход выполнен.\n";return key;
            }catch(const std::exception& e){std::cout<<"Ошибка: "<<e.what()<<'\n';}
        }
    }
    for(unsigned attempt=0;attempt<3;++attempt) {
        try {
            auto user=input("Логин",false);Password p("Пароль");auto key=login(file,user,p.text);
            std::cout<<"Вход выполнен\n";return key;
        }catch(const std::exception&){std::cout<<"Вход отклонён: неверные учётные данные или повреждён файл\n";}
    }
    throw std::runtime_error("Три неудачные попытки входа. Запустите программу повторно");
}
int run(const std::filesystem::path& dir) {
    std::cout<<"Защищённая система учёта продаж\n";
    try {
        DirectoryLock lock(dir);auto key=authenticate(dir);
        Store store(dir/"sales.bin",key.bytes),second(dir/"selected.bin",key.bytes,1);
        for(;;) {
            std::cout<<"\n1 Создать файл   2 Просмотр   3 Добавить\n"
                <<"4 Изменить поле   5 Удалить   6 Найти по ID\n"
                <<"7 Сортировка   8 Фильтрация   9 Второй файл\n"
                <<"10 Просмотр второго файла   11 Проверить транзакцию\n"
                <<"12 Проверить весь файл   13 Выручка за период   0 Выход\n"
                <<"Для отмены при вводе данных введите /\n";
            try {
                auto cmd=number(input("Команда"),13);
                if(cmd==0){std::cout<<"Работа завершена\n";return 0;}
                if(cmd==1){if(confirm()){store.create();std::cout<<"Исходный пустой файл создан\n";}else throw Cancel{};}
                if(cmd==2)table([&](const Sink& sink){store.scan(sink);});
                if(cmd==3){auto s=newSale();row(s);if(!confirm())throw Cancel{};store.add(s);std::cout<<"Продажа добавлена\n";}
                if(cmd==4){
                    auto id=idInput();auto result=store.find(id);if(!result)throw std::runtime_error("Запись не найдена");
                    Sale s=*result;row(s);
                    auto field=number(input("Поле: 1 дата, 2 товар, 3 категория, 4 количество, 5 цена, 6 оплата"),6);
                    switch(field){
                        case 1:s.timestamp=input("Дата YYYY-MM-DD HH:MM:SS");break;
                        case 2:s.product=input("Товар");break;
                        case 3:s.category=input("Категория");break;
                        case 4:s.quantity=static_cast<std::uint32_t>(number(input("Количество"),MaxQuantity));break;
                        case 5:s.unitPrice=money(input("Цена, рубли.копейки"));break;
                        case 6:s.payment=static_cast<std::uint8_t>(number(input("Оплата 1–3"),3));break;
                        default:throw std::runtime_error("Неизвестное поле");
                    }
                    s.total=s.quantity*s.unitPrice;validate(s);row(s);if(!confirm())throw Cancel{};
                    store.edit(id,s);std::cout<<"Продажа изменена\n";
                }
                if(cmd==5){auto id=idInput();auto result=store.find(id);if(!result)throw std::runtime_error("Запись не найдена");
                    row(*result);if(!confirm())throw Cancel{};store.erase(id);std::cout<<"Продажа удалена\n";}
                if(cmd==6||cmd==11){auto result=store.find(idInput());if(result){row(*result);if(cmd==11)std::cout<<"Целостность транзакции и содержащего файла подтверждена\n";}
                    else std::cout<<"Запись не найдена\n";}
                if(cmd==7){auto field=number(input("Поле: 1 ID, 2 дата, 3 товар, 4 категория, 5 сумма"),5);
                    auto direction=input("Направление: 1 возрастание, 2 убывание");
                    if(direction!="1"&&direction!="2")throw std::runtime_error("Неизвестное направление");
                    table([&](const Sink& sink){sorted(store,static_cast<SortField>(field),direction=="2",sink);});}
                if(cmd==8){auto category=input("Категория (пустая — все)");auto dates=period();auto minimum=money(input("Минимальная сумма, рубли.копейки"));
                    table([&](const Sink& sink){filtered(store,category,dates.first,dates.second,minimum,sink);});}
                if(cmd==9){auto category=input("Категория (пустая — все)");auto dates=period();
                    if(!confirm())throw Cancel{};store.select(second,category,dates.first,dates.second);std::cout<<"Второй файл сформирован\n";}
                if(cmd==10)table([&](const Sink& sink){second.scan(sink);});
                if(cmd==12){std::uint64_t count=0;store.scan([&](const Sale&){++count;});std::cout<<"Целостность файла подтверждена. Транзакций: "<<count<<'\n';}
                if(cmd==13){auto dates=period();auto value=store.revenue(dates.first,dates.second);std::cout<<"Проверенная выручка: "<<formatMoney(value)<<" руб.\n";}
            }catch(const Cancel&){std::cout<<"Операция отменена\n";}
             catch(const std::exception& e){std::cout<<"Ошибка: "<<e.what()<<'\n';}
        }
    }catch(const EndInput&){std::cout<<"Ввод завершён. Работа завершена\n";return 0;}
     catch(const std::exception& e){std::cerr<<"Ошибка запуска: "<<e.what()<<'\n';return 1;}
}
}
