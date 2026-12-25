# مستند طراحی و ارزیابی فاز دوم B-Minor

## ۱. هدف و سازگاری با فاز اول

این فاز یک front-end برای زبان B-Minor است، نه مفسر و نه تولیدکنندهٔ
کد ماشین. پیاده‌سازی از نسخهٔ فاز اول با commit پایهٔ `4c18bff` و
AST همان پروژه استفاده می‌کند. گرامر و Lexer فاز اول عوض نشده‌اند.
اصلاح Parser صرفاً سبب می‌شود بازهٔ یک تابع/بلاک ناقص تا EOF ادامه داشته
باشد؛ در نتیجه حوزه‌های معتبر در ابتدای متن ناقص برای IntelliSense حفظ
می‌شوند. موقعیت‌ها همان قرارداد فاز اول را دارند (خط و ستون یک‌مبنایی،
offset صفرمبنایی و بازهٔ نیمه‌باز).

مبنای قواعد، صورت پروژهٔ فاز دوم خصوصاً بخش‌های ۱ تا ۵ و تعریف زبان
کتابی (نه نسخه‌های جدیدتر و اختیاری شامل auto و #) است:

- Douglas Thain, [Introduction to Compilers and Language Design, Ch. 7](https://dthain.github.io/books/compiler/chapter7.pdf)، به‌ویژه 7.3، 7.4، 7.5، 7.6.
- [Appendix B: The B-Minor Language](https://dthain.github.io/books/compiler/chapterB.pdf)، به‌ویژه B.3 تا B.6.
- مستند گرامر قبلی: [grammar.ebnf](grammar.ebnf) و [design.md](design.md).

## ۲. معماری و ساختار فایل‌ها

```text
Source
  |
  v
Lexer -----------> lexical diagnostics
  |
  v
Parser ----------> syntax diagnostics
  |
  v
AST (with spans and optional recovery nodes)
  |
  v
Semantic Analyzer
  |-- Pass 1: scan global declarations and signatures
  |-- Pass 2: resolve references, check types, track reads/writes
  |
  +--> annotated AST
  +--> hierarchical scope tree / symbol table
  +--> semantic diagnostics
  |
  +--> IntelliSense (cursor + AST-derived scopes + tokens)
        |-- visible symbols / prefix / argument-type ranking
        +-- hover via resolved symbol occurrence
```

| فایل | مسئولیت |
|---|---|
| `include/bminor/source.hpp` | Token، Span، Source و Diagnostic؛ severity و code برای Diagnostic و وضعیت بسته‌نشدن delimiter برای Token. |
| `include/bminor/ast.hpp`, `src/parser.cpp`, `src/ast.cpp` | AST فاز اول؛ حاشیه‌نویسی نوع، شناسهٔ نماد و علامت بلوک ناقص. |
| `include/bminor/semantic.hpp` | قرارداد عمومی Type، Symbol، Scope و SemanticResult. |
| `src/types.cpp` | نمایش نوع، تساوی ساختاری، سازگاری آرگومان آرایه‌ای. |
| `src/symbols.cpp` | lookup، visible، scope_at و symbol_at. |
| `src/semantic.cpp` | پیمایش دو مرحله‌ای، name resolution و type checking، تحلیل initialization و usage، بازیابی معنایی. |
| `include/bminor/intellisense.hpp`, `src/intellisense.cpp` | تبدیل موقعیت، تشخیص زمینهٔ تکمیل و تولید پیشنهاد. |
| `src/json.cpp` | خروجی JSON معتبر با escaping و اطلاعات دقیق موقعیت. |
| `src/main.cpp` | CLI، ترکیب تشخیص‌های سه مرحله، کد خروج و نمایش. |
| `tests/test_cli.py`, `tests/test_semantic.py` | آزمون‌های رگرسیون فاز اول و آزمون‌های فاز دوم. |
| `scripts/demo.py` | نمایش خواناتر خروجی واقعی CLI برای ارائه. |

## ۳. جدول نماد و مدیریت حوزه (۲۵ امتیاز)

هر Scope دارای شناسهٔ پایدار عددی، parent، فرزندان، بازهٔ منبع و
`unordered_map<name, SymbolId>` است. جدول اصلی نمادها در یک vector قرار دارد؛
شناسه‌های عددی مستقل از جابه‌جایی حافظه‌اند. جداسازی حوزه‌ها باعث می‌شود
نمادهای هم‌نام اشتباه نشوند. ریشه global است؛ حوزهٔ تابع شامل پارامترها
و اعلان‌های بلاک مستقیم بدنه است. هر بلاک داخلی حوزهٔ جداگانه دارد.
پارامترهای prototype در حوزهٔ موقت خودشان ثبت می‌شوند و در حوزهٔ global
قابل مشاهده نیستند.

هر Symbol اطلاعات خواسته‌شده را دارد:

- `name`, `kind` (variable / function / parameter)،
  `type` (نوع ساختاری و نمایش رشته‌ای)، `scope` (شناسهٔ Scope).
- `definition_loc`: نام فایل، شماره خط و ستون، offset و length؛ برای تابع
  اولین اعلانِ معتبر است. `declarations` همهٔ prototype/definitionهای
  سازگار را نگه می‌دارد. `has_definition` فرق prototype و تعریف را نشان می‌دهد.
- `references`: محل همهٔ ارجاع‌های شناسهٔ حل‌شده با دو پرچم read/write.
  انتساب ساده، استفادهٔ نوشتنی است؛ ++ و -- هم خواندن و هم نوشتن‌اند.
- `signature`: نوع پارامترها و نوع بازگشتی تابع (نام پارامتر جزو امضا نیست).
- `is_initialized`: خلاصهٔ این که نماد مقدار اولیه/انتساب معتبر داشته
  و در تحلیل هیچ خواندنِ پیش از مقداردهی برای آن ثبت نشده است.
  `has_uninitialized_read` تشخیص قبلی را حتی پس از انتساب بعدی حفظ می‌کند.
- `is_used`: نماد حداقل یک‌بار خوانده شده است؛ نوشتنِ صرف خواندن نیست.

### دو مرحلهٔ تحلیل

۱. پیمایش فرزندان Program بدون ورود به بدنه‌ها، نوع متغیرهای global و
امضای prototype و definition را استخراج می‌کند. اعلان‌های سازگار تابع
در یک Symbol ادغام می‌شوند؛ تعریف دوم، نام تکراری متغیر و امضای ناسازگار
خطا هستند. نام پارامترها می‌تواند در prototype و definition متفاوت باشد.

۲. پیمایش دوبارهٔ AST، حوزه‌ها را ایجاد کرده، اعلان‌های محلی را به ترتیب
منبع ثبت و عبارت‌ها را بررسی می‌کند.

**ترتیب اعلان:** مرحلهٔ اول به معنی قابل استفاده بودن هر نام پیش از اعلان
نیست. lookup شرط موقعیت منبع را اعمال می‌کند. فراخوانی تابعی که prototype
یا تعریف آن قبلاً آمده معتبر است؛ تابع می‌تواند در بدنهٔ خودش بازگشتی باشد؛
فراخوانی به تابعی که هیچ اعلان قبلی در منبع ندارد خطاست (حتی اگر امضایش در
مرحلهٔ اول اسکن شده باشد). این تصمیم مطابق قید صریح صورت پروژه دربارهٔ
اعتبار ارجاع پیشرو و حوزهٔ سبک C اتخاذ شده است.

## ۴. Name Resolution (۱۵ امتیاز)

در زمان مراجعه به Identifier، از حوزهٔ فعلی شروع می‌کنیم. اگر نام در
آن حوزه وجود نداشت یا اعلان هنوز به مکان استفاده نرسیده بود، به parent
می‌رویم و تا global ادامه می‌دهیم. اگر هیچ نماد قابل مشاهده‌ای پیدا نشد،
Undefined Symbol گزارش می‌شود. در صورت یافتن، شناسهٔ نماد در
`SemanticResult::bindings[NodeId]` و خود AST (`symbol_annotation`) ذخیره می‌شود.
محل استفاده به references همان نماد اضافه می‌شود.

اگر اعلان محلی همان نام یک اعلان قابل مشاهده در حوزهٔ بیرونی را داشته
باشد، Shadowing با شدت Warning گزارش می‌شود، اما نماد جدید واقعاً
ساخته و در حوزهٔ داخلی استفاده می‌شود. اگر نام در همان حوزه قبلاً وجود
داشته باشد، Duplicate Declaration خطاست و ورودی معتبر اول حفظ می‌شود.

پیچیدگی متوسط lookup برابر O(h) است که h عمق حوزه است (به فرض lookup
متوسط O(1) در hash map). جدول نماد و AST به تعداد اعلان‌ها، گره‌ها و
ارجاع‌ها فضا نیاز دارند. برای تکمیل، از نزدیک‌ترین حوزه به بیرون حرکت
می‌کنیم و اولین نام قابل مشاهده را برمی‌داریم.

## ۵. Type Checking (۲۵ امتیاز)

`Type` از نوع‌های پایه و دو نوع مرکب Array و Function ساخته می‌شود.
عنصر آرایه و نوع بازگشتی به صورت subtype ذخیره می‌شوند؛ ابعاد و پارامترها
جزء ساختار نوع‌اند. تساوی نوع به صورت بازگشتی و بدون تبدیل ضمنی است.

| ساختار | قاعده |
|---|---|
| literal | integer، boolean، char، string؛ عدد صحیح signed 64-bit |
| `+ - * / % ^` | هر دو integer؛ نتیجه integer |
| `-x` و `x++ / x--` | integer؛ عملگر postfix نیازمند lvalue معتبر |
| `! && ||` | boolean؛ نتیجه boolean |
| `< <= > >=` | فقط دو integer؛ نتیجه boolean |
| `== !=` | نوع پایهٔ یکسان (integer/boolean/char/string)؛ نه array/function/void |
| `=` | lvalue اسکالر یا عنصر اسکالر آرایه با نوع دقیقاً یکسان؛ نتیجه نوع مقصد |
| declaration | نوع initializer برابر نوع اعلان؛ آرایهٔ تودرتو با brace list و ابعاد صحیح |
| subscript | base از نوع array، index از نوع integer؛ نتیجه نوع عنصر |
| function call | callee از نوع function، تعداد آرگومان دقیق، نوع هر آرگومان سازگار با امضا |
| return | نوع دقیقاً مطابق نوع بازگشتی تابع؛ `return;` تنها برای void |
| if / for | شرط boolean؛ حذف شرط در for مطابق گرامر مجاز است |
| print | نوع‌های پایهٔ قابل چاپ؛ تابع، void و کل آرایه مستقیماً چاپ نمی‌شوند |

برای پارامتر `array [] T` اندازهٔ آرایهٔ آرگومان می‌تواند متغیر باشد اما
نوع عناصر و ابعاد مشخص‌شده باید سازگار باشند. مثال:

```text
read: function integer (a: array [] integer);
x: array [3] integer = {1,2,3};
```

پارامتر unsized با آرایهٔ sized از همان نوع عنصر سازگار است. بعد ثابت
در امضا یا آرگومان باید مطابق باشد. در نسخهٔ فعلی initializer آرایه
به شکل brace با تعداد عناصر دقیق پذیرفته می‌شود؛ کپی/انتساب کل آرایه
مانند C مجاز نیست و انتساب عناصر مجاز است. این جزئیات به‌عنوان تصمیم
طراحی برای مواردی که متن صورت پروژه صریح نیست مستند شده‌اند.

initializer سراسری باید عبارت ثابت (literal یا ترکیبی از عملگرهای ثابت)
باشد؛ initializer محلی می‌تواند عبارت زمان اجرا باشد. برای هر گرهٔ عبارت
تابع `expr` نوع محاسبه‌شده را به AST می‌افزاید. هنگام خطای معنایی، نوع
`<unknown>` به بالا منتقل می‌شود تا مثلاً یک متغیر تعریف‌نشده در یک
عبارت بزرگ چندین خطای ساختگیِ type mismatch ایجاد نکند.
پیمایش خواهرگره‌های معتبر ادامه دارد.

### هشدار مقداردهی اولیه

برای هر نقطه یک مجموعهٔ نمادهای قطعاً مقداردهی‌شده (initialized set)
نگه می‌داریم. پارامترها، globalها (مقدار اولیهٔ پیش‌فرض) و آرایه‌های
بدون initializer (صفرشده طبق تعریف B-Minor) مقداردهی‌شده‌اند. متغیر
محلی اسکالر بدون initializer ابتدا عضو مجموعه نیست؛ پس از انتساب معتبر
عضو می‌شود. هنگام خواندن متغیر محلی نامقداردهی‌شده، Warning تولید می‌شود.

در if، مجموعهٔ اجرای شاخهٔ true و false اشتراک گرفته می‌شود؛ در for
پس از init و condition، انتساب صرفاً داخل بدنه/step لزوماً بعد از حلقه
برقرار نیست زیرا حلقه ممکن است صفر بار اجرا شود. برای && و || نیز
احتمال اجرا نشدن عملوند راست رعایت می‌شود. تحلیل محافظه‌کارانه است،
مقادیر ثابت و مسیرهای منتهی به return را برای reachability تحلیل نمی‌کند،
در نتیجه ممکن است هشدار محافظه‌کارانه بدهد. پارامترهای prototype و
توابع به‌خاطر unused بودن Info نمی‌گیرند چون بخشی از قرارداد API هستند؛
متغیرهای نوشته‌شده ولی هرگز خوانده‌نشده Info می‌گیرند.

## ۶. IntelliSense (۱۵ امتیاز + Hover)

API مستقل از رابط گرافیکی است و با فایل و مکان‌نما کار می‌کند. در ابتدا
`cursor_offset` خط/ستون را به offset تبدیل می‌کند. از AST بازیابی‌شده
ساختار حوزه و جدول نماد تولید می‌شود؛ innermost scope با بازهٔ منبع
و درخت حوزه محاسبه می‌شود. سپس visible به ترتیب scope chain و موقعیت
اعلان نمادها را می‌یابد. هیچ نماد خارج از حوزه یا بعد از مکان‌نما پیشنهاد
نمی‌شود. پیشوند با مقایسهٔ case-sensitive فیلتر می‌شود.

تشخیص زمینه با توکن‌های Lexer در اطراف مکان‌نما انجام می‌شود:

- بعد از `:`، `array [...] ` یا `function`: پیشنهاد نوع‌های مناسب؛
- ابتدای عبارت/دستور: متغیر، پارامتر یا تابع قابل مشاهده؛
- وسط شناسه: تطبیق پیشوند؛
- در call: پشتهٔ delimiterها بازهٔ آرگومان فعلی را تشخیص می‌دهد؛
  کاماهای داخل call تودرتو به آرگومان بیرونی تعلق ندارند. callee حل‌شده
  از جدول نماد (یا binding موجود) و نوع پارامتر مربوط استخراج می‌شود.
  پیشنهادهای سازگار با آن نوع (برای تابع، نوع خروجیِ فراخوانی) rank=0
  و بقیه rank=1 هستند. بقیه حفظ می‌شوند چون یک آرگومان ممکن است عبارت
  ترکیبی باشد: مثلاً برای boolean، یک integer می‌تواند آغاز `x>0` باشد.
  اگر callee معتبر نیست، پیشوند و حوزه همچنان مبنای پیشنهاد خواهند بود.
- داخل کامنت یا literal، پیشنهاد نماد ارائه نمی‌شود؛ حتی در مکان‌نمای
  انتهای literal یا کامنت ناتمام در EOF یا پایان خط. Lexer وضعیت
  `unterminated` را روی Token ثبت می‌کند. توکن بسته‌شده، حتی اگر به علت
  دیگری نامعتبر باشد، مکان‌نمای بعد از خود را از تکمیل محروم نمی‌کند.
- در بازیابی زمینهٔ فراخوانی، رسیدن به مرز دستور (مانند `;` یا
  `print` و `return`) قاب‌های ناقص پرانتز و اندیس را حذف می‌کند تا نوع
  پارامتر یک فراخوانی خراب به دستور بعدی منتقل نشود. دو semicolon
  داخل header حلقهٔ for، قاب خود حلقه را حفظ می‌کنند. فراخوانی با callee
  پرانتزدار مانند `((f))(x)` از فراخوانی نتیجهٔ یک call مانند
  `g(f)(x)` متمایز می‌شود.

Fuzzy matching الزامی نیست و پیاده‌سازی نشده است. در کد ناقص، Parser
از Error Node و بلوک ناقص استفاده می‌کند؛ تکمیل لزوماً منتظر AST کامل نیست.
در بخش‌هایی که Header تابع یا declaration به نحوی خراب است که Parser آن
را کاملاً کنار گذاشته، تنها نمادهای قبلاً بازیابی‌شده تضمین می‌شوند.

Hover با متن نام تنها کار نمی‌کند: موقعیت دقیق باید داخل بازه declaration
یا reference ثبت‌شده باشد. سپس همان SymbolId و اطلاعات نوع، نوع نماد،
محل اعلان، signature و references برگردانده می‌شود؛ برای شناسهٔ حل‌نشده
یا غیرشناسه، null برمی‌گردد.

## ۷. Diagnostic System (۱۰ امتیاز)

Lexer و Parser فاز اول حفظ شده‌اند. Semantic روی قسمت معتبر AST حتی
در حضور خطای لغوی/نحوی اجرا می‌شود. پیام‌ها با offset مرتب و با
`--diagnostics` به شکل JSON صادر می‌شوند:

```json
{
  "phase": "semantic",
  "severity": "error",
  "code": "assignment-type",
  "message": "type mismatch in assignment: expected boolean, got integer",
  "file": "examples/semantic-errors.bminor",
  "line": 10,
  "column": 7,
  "length": 1,
  "offset": 341,
  "end_line": 10,
  "end_column": 8
}
```

این نمونه از فایل مثال با اجرای واقعی CLI به‌دست آمده است. offset و پایان
بازه از متن فایل در زمان اجرا استخراج می‌شوند.
خطاهای پایان فایل طول صفر دارند. Error برای تخلف از قواعد، Warning برای
shadowing و uninitialized-read و Info برای unused-variable است.
هیچ خطای semantic منجر به توقف اجباری پیمایش نمی‌شود.

## ۸. آزمون و پوشش معیارهای ارزیابی (۱۰ امتیاز کیفیت)

| بخش صورت پروژه | آزمون‌ها / نمونه‌ها |
|---|---|
| ۲۵: symbol table & scope | prototype/definition، duplicate parameter، nested_scope، declaration_order |
| ۱۵: name resolution | forward_prototype، recursion، undefined، shadowing، out_of_scope، hover |
| ۲۵: type checking | all_types، illegal_operations، array_dimensions، assignment، function_call، return_and_conditions |
| ۱۵: completion | prefix_scope، incomplete_eof، grouped/nested call، type_context، argument_rank |
| ۱۰: diagnostics | range_crlf، undefined_non_cascading، all severity levels، warning/info exit code |
| ۱۰: quality | ۳۲ آزمون فاز اول، ۴۰ آزمون فاز دوم، نمونه‌های قابل اجرا، مستندات و ساخت C++17 |

اجرای `make test` یا اسکریپت PowerShell هر دو مجموعه را اجرا می‌کند.
در زمان آماده‌سازی نسخه، هر ۷۲ آزمون در Linux با g++ پاس شده‌اند؛
اجرای همان آزمون‌ها با UndefinedBehaviorSanitizer و -Werror نیز موفق بود.
اسکریپت PowerShell هر دو مجموعهٔ آزمون را اجرا می‌کند.
تمامی ۷۲ آزمون پروژه در محیط Windows نیز با موفقیت اجرا شده‌اند.

## ۹. راهنمای ارائه

1. ابتدا اجرای `make test` و سپس `python3 scripts/demo.py` را نمایش دهید.
2. در `semantic-demo.bminor` نشان دهید چرا دو g با شناسه و نوع متفاوت به
   دو حوزه متصل هستند. prototype تابع factorial با تعریف سازگار ادغام شده
   و recursion مجاز است. اجرای `--symbols` و `--semantic-ast` را نشان دهید.
3. در `semantic-errors.bminor` یک خطای معنایی، یک Warning و یک Info را نشان
   دهید؛ سپس خطاهای lexer/parser و خطای معنایی بعد از آن‌ها را در JSON پیدا
   کنید. چرا نوع unknown باعث جلوگیری از cascade می‌شود؟
4. تکمیل `res` در فایل ناقص باید result را بدهد ولی resultInner را نه.
   در incomplete call، z_char اول می‌آید چون پارامتر char است.
5. Hover در line 10 column 13 روی g داخلی، boolean و محل تعریف خط 9 را
   برمی‌گرداند. روی g در line 12 column 11، integer global برمی‌گردد.
6. تفاوت scan سراسری با visibility بر حسب موقعیت، type equality بازگشتی،
   نحوهٔ ثبت read/write و تفاوت خطای duplicate با هشدار shadowing را توضیح دهید.

## ۱۰. محدودیت‌ها و تصمیم‌های قابل بازبینی

- تحلیل یک فایل در هر اجراست؛ لینک‌کردن external prototype، تولید کد،
  اجرای برنامه، کنترل وجود main و تحلیل کامل همهٔ مسیرهای return خارج از
  دامنهٔ این فازند. Fragment معتبر می‌تواند بدون main تحلیل شود.
- تحلیل جریانِ initialization محافظه‌کارانه و درون‌تابعی است؛ تحلیل
  reachability، اثر جانبی توابع، مقدار‌یابی ثابت و بررسی runtime bounds
  آرایه وظیفهٔ این فاز نیست.
- برای جلوگیری از اتمام پشته در ورودی بسیار عمیق، تحلیل عبارت سقف ۱۰۲۴
  گرهٔ تو در تو دارد؛ Parser فاز اول نیز حد عمق مستقل دارد.
- گرامر فاز اول (while رزروشده، عدم auto/float، آرایه با اندازهٔ literal،
  عدم تعریف تابع تو در تو) حفظ شده است. تصمیم‌های اندازه/عنصر آرایه،
  global initializer، ترتیب اعلان و عدم تبدیل ضمنی صریح هستند.
- CLI و JSON انتخاب رابط ارائه‌اند؛ extension برای VS Code یا Language
  Server بخشی از صورت پروژه نیست.
- تاریخچهٔ فاز اول در مخزن حفظ شده است. فایل‌های فاز دوم تغییرات آمادهٔ
  بازبینی هستند و هیچ تاریخچهٔ ساختگی برای مشارکت اعضا ایجاد نشده است.
  هر عضو باید طبق ضوابط درس مشارکت واقعی و قابل احراز داشته باشد.
