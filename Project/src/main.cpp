#include "menu.hpp"
#include <iostream>
#include <string>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
#ifdef _WIN32
int wmain(int argc,wchar_t** argv){
    using Argument=std::wstring;
    const Argument help=L"--help",data=L"--data";
    SetConsoleOutputCP(CP_UTF8);SetConsoleCP(CP_UTF8);
#else
int main(int argc,char** argv){
    using Argument=std::string;
    const Argument help="--help",data="--data";
#endif
    if(argc==2&&Argument(argv[1])==help){
        std::cout<<"secure_sales [--data КАТАЛОГ]\nПо умолчанию: runtime в текущем каталоге.\n";return 0;
    }
    if(argc!=1&&(argc!=3||Argument(argv[1])!=data)){
        std::cerr<<"Использование: secure_sales [--data КАТАЛОГ]\n";return 2;
    }
    return sales::run(argc==3?std::filesystem::path(argv[2]):std::filesystem::path("runtime"));
}
