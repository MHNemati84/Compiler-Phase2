# فاز اول کامپایلر B-Minor

این پروژه تحلیل لغوی، تحلیل نحوی، نمایش AST و رنگ‌آمیزی مبتنی بر AST را با
C++17 پیاده می‌کند. برای ساخت و اجرای برنامه فقط یک کامپایلر C++17 لازم است.
دستورهای زیر در ترمینال از پوشهٔ پروژه اجرا می‌شوند.

```sh
make
./build/bminor --tokens examples/demo.bminor
./build/bminor --ast examples/demo.bminor
./build/bminor --ansi examples/demo.bminor
./build/bminor --html examples/demo.bminor > demo.html
make test
```

فایل `demo.html` را در مرورگر باز کنید. اجرای تست‌ها به Python 3 و
کتابخانهٔ استاندارد آن نیاز دارد. در محیطی که Make نصب نیست، می‌توان فایل‌های
`src/*.cpp` را با C++17 و با افزودن پوشهٔ `include` به مسیر سرآیند کامپایل
کرد. برای نمونه در Bash دستور
`c++ -std=c++17 -Wall -Wextra -Wpedantic -Iinclude src/*.cpp -o bminor`
کافی است.

### ساخت و اجرای آزمون‌ها در Windows PowerShell (بدون Make)

پیش‌نیازها: `g++` سازگار با C++17 (برای نمونه MSYS2 UCRT64)، Python 3، و
قرار داشتن هر دو دستور در `PATH` ویندوز. از ریشهٔ پروژه اجرا کنید:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\build-and-test.ps1
```

اسکریپت از هر پوشه‌ای قابل اجراست، فایل‌های `src/*.cpp` را به
`build/bminor.exe` کامپایل می‌کند، و در صورت موفقیت کامپایل،
`tests/test_cli.py` را اجرا می‌کند. در صورت خطای کامپایل یا تست، با خطا
متوقف می‌شود. پوشهٔ `build` از پیش در `.gitignore` قرار دارد.

اگر قالب خروجی را مشخص نکنید، ANSI انتخاب می‌شود. به‌جای نام فایل می‌توان
`-` را برای standard input داد. تشخیص‌های خطا روی stderr و خروجی انتخاب‌شده
روی stdout نوشته می‌شوند. کد خروج ۰ یعنی موفقیت، ۱ یعنی خطای منبع و ۲ یعنی
خطای آرگومان یا ورودی/خروجی. در حالت `--tokens` تنها مرحلهٔ تحلیل لغوی اجرا
می‌شود. نمونهٔ `examples/errors.bminor` عمداً چند خطا دارد تا ادامهٔ تحلیل
پس از خطا دیده شود.

| فایل | محتوا |
|---|---|
| [docs/lexical-rules.md](docs/lexical-rules.md) | قواعد رسمی توکن‌ها، اولویت‌ها و قرارداد موقعیت |
| [docs/grammar.ebnf](docs/grammar.ebnf) | گرامر کامل پیاده‌شده |
| [docs/parser-notes.md](docs/parser-notes.md) | راهنمای گرامر، تقدم عملگرها، Lookahead و بازیابی خطا |
| [docs/design.md](docs/design.md) | نسخهٔ مرجع، فرض‌ها، تصمیم‌های Parser و AST، و بازیابی خطا |
| [tests/test_cli.py](tests/test_cli.py) | آزمون‌های ورودی معتبر و نامعتبر و آزمون صحت هر دو قالب خروجی |

مبنای گرامر نسخهٔ کتابی B-Minor است. آرشیو صورت پروژه جزئیات نسخهٔ تدریس‌شده
را مشخص نمی‌کند. فرض‌هایی که روی پذیرش کد تأثیر می‌گذارند در مستند طراحی
ثبت شده‌اند.
