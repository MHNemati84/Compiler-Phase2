# کامپایلر B-Minor — فاز اول و دوم

## مشخصات پروژه

- نام و نام خانوادگی: محمدحسین نعمتی
- شماره دانشجویی: 40212048
- دانشگاه: دانشگاه صنعتی امیرکبیر
- درس: اصول طراحی کامپایلر
- استاد: دکتر شیرعلی شهرضا
- عنوان فاز دوم: Semantic Analysis and IntelliSense
- اعضای گروه: تک‌نفره

## فاز اول: تحلیل لغوی و نحوی

در فاز اول، پروژه تحلیل لغوی، تحلیل نحوی، نمایش AST و رنگ‌آمیزی مبتنی بر AST را با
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
هر دو مجموعهٔ آزمون در پوشهٔ `tests/` را اجرا می‌کند. در صورت خطای کامپایل یا تست، با خطا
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

---

## فاز دوم: تحلیل معنایی و IntelliSense

این نسخه ادامهٔ همان پروژهٔ فاز اول است؛ Lexer، Parser، AST و رنگ‌آمیزی
قبلی حفظ شده‌اند. علاوه بر حالت‌های فاز اول، تحلیل معنایی، جدول نماد
سلسله‌مراتبی، بررسی نوع، تکمیل خودکار وابسته به حوزه و Hover ارائه می‌شود.
هیچ وابستگی خارجی به جز کامپایلر C++17 و برای تست‌ها Python 3 وجود ندارد.

### راه‌اندازی سریع

Linux / macOS (از ریشهٔ مخزن):

```sh
make
make test
./build/bminor --check examples/semantic-demo.bminor
./build/bminor --diagnostics examples/semantic-errors.bminor
./build/bminor --semantic-ast examples/semantic-demo.bminor
./build/bminor --symbols examples/semantic-demo.bminor
./build/bminor --complete examples/complete-prefix.bminor 4 8
./build/bminor --complete examples/complete-call.bminor 5 15
./build/bminor --complete examples/complete-type.bminor 2 16
./build/bminor --hover examples/semantic-demo.bminor 10 13
```

Windows (MSYS2 UCRT64 g++ و Python در PATH):

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\build-and-test.ps1
.\build\bminor.exe --check examples/semantic-demo.bminor
.\build\bminor.exe --diagnostics examples/semantic-errors.bminor
.\build\bminor.exe --semantic-ast examples/semantic-demo.bminor
.\build\bminor.exe --symbols examples/semantic-demo.bminor
.\build\bminor.exe --complete examples/complete-prefix.bminor 4 8
.\build\bminor.exe --complete examples/complete-call.bminor 5 15
.\build\bminor.exe --complete examples/complete-type.bminor 2 16
.\build\bminor.exe --hover examples/semantic-demo.bminor 10 13
```

مجموعهٔ آزمون نهایی شامل ۷۶ آزمون (۳۲ آزمون فاز اول و ۴۴ آزمون فاز دوم)
است. موارد مرزی تکمیل در کامنت و literal ناتمام، بازیابی اعلان پس از فراخوانی
ناقص، فراخوانی‌های تودرتوی حل‌نشده و پرانتزهای فراخوانی در تست‌های رگرسیون
بررسی می‌شوند. تمامی ۷۶ آزمون نسخهٔ فعلی در Linux موفق بوده‌اند.
۷۲ آزمون نسخهٔ پیش از این اصلاح در Windows نیز با موفقیت اجرا شده‌اند؛
اجرای مجموعهٔ ۷۶ آزمونی در Windows پس از دریافت اصلاحات باید تکرار شود.

نمایش خواناتر همهٔ قابلیت‌ها برای ارائه (پس از build):

```sh
python3 scripts/demo.py
```

در ویندوز از `python scripts/demo.py` استفاده کنید.

### قرارداد CLI

| حالت | خروجی |
|---|---|
| `--tokens` | توکن‌ها؛ فقط تحلیل لغوی |
| `--ast` | AST نحوی اولیه، بدون Type Annotation (سازگار با فاز اول) |
| `--ansi` / `--html` | رنگ‌آمیزی فاز اول |
| `--check` | تعداد error/warning/info در stdout، پیام‌های انسانی در stderr |
| `--semantic-ast` | AST حاوی نوع محاسبه‌شده و شناسهٔ نمادِ اعلان/ارجاع |
| `--symbols` | JSON شامل درخت حوزه‌ها و تمام نمادها و ارجاع‌های آن‌ها |
| `--diagnostics` | آرایهٔ JSON تمام تشخیص‌های لغوی، نحوی و معنایی |
| `--complete SOURCE LINE COLUMN` | JSON پیشنهادها، پیشوند و نوع مورد انتظار |
| `--hover SOURCE LINE COLUMN` | JSON نماد متصل به شناسهٔ دقیق در موقعیت داده‌شده؛ در غیر این صورت null |

خط و ستون از ۱ شروع می‌شوند؛ ستون و طول بر حسب byte است و انتهای بازه
exclusive است. ستون بلافاصله بعد از آخرین نویسهٔ خط نیز برای مکان‌نما مجاز است.
برای Hover موقعیت داخل شناسه را وارد کنید. برای Completion مکان‌نما بلافاصله
بعد از پیشوند است. در صورت استفاده از `-`، متن از stdin خوانده می‌شود.

کد خروج ۰ در حالت‌های تحلیل یعنی خطای Error وجود ندارد (Warning و Info خطا
محسوب نمی‌شوند)، ۱ یعنی حداقل یک Error، و ۲ یعنی آرگومان نامعتبر یا مشکل I/O.
Completion و Hover در صورت موفقیت پرس‌وجو ۰ برمی‌گردانند، حتی اگر منبع هنوز
خطای نحوی یا معنایی داشته باشد. خروجی JSON را می‌توان مستقیم در ابزارهای دیگر
پردازش کرد؛ در حالت Diagnostics و پرس‌وجوهای IDE، stderr برای مشکل اجرایی است.

مستند تفصیلی معماری، جدول انطباق با معیارها، تصمیم‌ها، محدودیت‌ها و راهنمای
ارائه: [docs/phase2-design.md](docs/phase2-design.md).

## تاریخچه توسعه

فاز دوم پروژه بر مبنای پیاده‌سازی فاز اول توسعه یافته است.
تاریخچه اصلی Git فاز اول در این مخزن حفظ شده است.

مخزن فاز اول:
https://github.com/MHNemati84/Compiler-phase1

مخزن فاز دوم:
https://github.com/MHNemati84/Compiler-Phase2
