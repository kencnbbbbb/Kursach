#include "menu.hpp"
#include <iostream>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
int main(int argc,char** argv){
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);SetConsoleCP(CP_UTF8);
#endif
    if(argc==2&&std::string(argv[1])=="--help"){
        std::cout<<"secure_sales [--data КАТАЛОГ]\nПо умолчанию: runtime в текущем каталоге.\n";return 0;
    }
    if(argc!=1&&(argc!=3||std::string(argv[1])!="--data")){
        std::cerr<<"Использование: secure_sales [--data КАТАЛОГ]\n";return 2;
    }
    return sales::run(argc==3?std::filesystem::u8path(argv[2]):std::filesystem::path("runtime"));
}
