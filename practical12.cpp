// Практичне заняття 12. Варіант 2. Інтернет-магазин (за зразком Rozetka).
// Програмне завдання з аналізу даних (РН9): прогноз кількості замовлень на день.
//
// Метод: лінійна регресія (метод найменших квадратів) для логарифма кількості замовлень
// з ознаками тренду, дня тижня, річної сезонності та акційних періодів.
// Порівнюється з простим базовим прогнозом «повторити останній тиждень».
//
// Запуск:  g++ -std=c++17 -O2 -o practical12 practical12.cpp
//          ./practical12              (створює дані, якщо їх немає, і виконує аналіз)
//          ./practical12 generate     (лише створити data/orders_raw.csv)
//          ./practical12 analyze      (лише аналіз наявного data/orders_raw.csv)
//
// Дані ШТУЧНІ: це імітація щоденної статистики інтернет-магазину. Реальні дані Rozetka непублічні.

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>
using namespace std;

const double PI = 3.14159265358979323846;
const double NAN_VAL = numeric_limits<double>::quiet_NaN();
inline bool isNA(double v) { return std::isnan(v); }

// ---------- Робота з датами (дні від 1970-01-01) ----------
long daysFromCivil(int y, int m, int d) {
    y -= m <= 2;
    long era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long)doe - 719468;
}
void civilFromDays(long z, int& y, int& m, int& d) {
    z += 719468;
    long era = (z >= 0 ? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = (int)yoe + (int)era * 400;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp < 10 ? mp + 3 : mp - 9;
    y += m <= 2;
}
int weekdayMon0(long z) { return (int)((z + 3) % 7); }  // 0 = понеділок
string isoDate(long z) {
    int y, m, d; civilFromDays(z, y, m, d);
    ostringstream o; o << setfill('0') << setw(4) << y << '-' << setw(2) << m << '-' << setw(2) << d;
    return o.str();
}
string dotDate(long z) {
    int y, m, d; civilFromDays(z, y, m, d);
    ostringstream o; o << setfill('0') << setw(2) << d << '.' << setw(2) << m << '.' << setw(4) << y;
    return o.str();
}
long blackFriday(int year) {  // остання п'ятниця листопада
    long z = daysFromCivil(year, 11, 30);
    while (weekdayMon0(z) != 4) z--;
    return z;
}
bool inBlackFridayWindow(long z) {  // п'ятниця ± 3 дні
    int y, m, d; civilFromDays(z, y, m, d);
    long bf = blackFriday(y);
    return z >= bf - 3 && z <= bf + 3;
}
bool inNewYearSeason(long z) {  // 15–31 грудня
    int y, m, d; civilFromDays(z, y, m, d);
    return m == 12 && d >= 15;
}

const long START = daysFromCivil(2024, 1, 1);
const long HIST_END = daysFromCivil(2026, 11, 22);  // остання дата історії (неділя)
const int HORIZON = 28;                              // прогноз на 4 тижні

// ---------- Крок 1. Формування набору даних (синтетичного) ----------
// Параметри «істинного» процесу відомі, тому далі можна перевірити, чи відновлює їх модель.
const double TRUE_BASE = 1000.0, TRUE_GROWTH = 1.18, TRUE_BF = 2.1, TRUE_NY = 1.35, NOISE = 0.07;
const double TRUE_WD[7] = {1.00, 1.02, 1.00, 1.03, 1.05, 0.92, 0.88};

string withSpaces(long v) {  // 1234567 -> "1 234 567"
    string s = to_string(v), r;
    int c = 0;
    for (int i = (int)s.size() - 1; i >= 0; i--) {
        r += s[i];
        if (++c % 3 == 0 && i > 0) r += ' ';
    }
    reverse(r.begin(), r.end());
    return r;
}

void generateRaw(const string& path) {
    mt19937_64 rng(20261126);
    normal_distribution<double> N01(0.0, 1.0);
    uniform_real_distribution<double> U(0.0, 1.0);
    int n = (int)(HIST_END - START + 1);

    vector<double> orders(n), revenue(n), sessions(n);
    for (int i = 0; i < n; i++) {
        long z = START + i;
        int y, m, d; civilFromDays(z, y, m, d);
        double doy = (double)(z - daysFromCivil(y, 1, 1) + 1);
        double lg = log(TRUE_BASE) + log(TRUE_GROWTH) * i / 365.0 + log(TRUE_WD[weekdayMon0(z)])
                  + 0.08 * cos(2 * PI * (doy - 350.0) / 365.0)
                  + (inBlackFridayWindow(z) ? log(TRUE_BF) : 0.0)
                  + (inNewYearSeason(z) ? log(TRUE_NY) : 0.0) + NOISE * N01(rng);
        orders[i] = max(1.0, round(exp(lg)));
        double check = 1450.0 * (inBlackFridayWindow(z) ? 0.92 : 1.0) * exp(0.04 * N01(rng));
        revenue[i] = round(orders[i] * check * 100.0) / 100.0;
        sessions[i] = round(orders[i] / (0.026 * exp(0.05 * N01(rng))));
    }
    // Свідомо вносимо дефекти, типові для вивантажень з реальних систем.
    vector<int> outage, spikes;
    while (outage.size() < 3) { int i = (int)(U(rng) * n); long z = START + i; if (!inBlackFridayWindow(z) && orders[i] > 0) { outage.push_back(i); orders[i] = 0; revenue[i] = 0; } }
    while (spikes.size() < 3) { int i = (int)(U(rng) * n); long z = START + i; if (!inBlackFridayWindow(z) && orders[i] > 0) { spikes.push_back(i); orders[i] *= 8; revenue[i] *= 8; } }

    vector<string> lines;
    for (int i = 0; i < n; i++) {
        if (U(rng) < 0.005) continue;  // день повністю відсутній у вивантаженні
        long z = START + i;
        string date = (U(rng) < 0.12) ? dotDate(z) : isoDate(z);  // два формати дат
        string ord;
        if (U(rng) < 0.015) ord = (U(rng) < 0.5) ? "" : "NA";     // пропуски
        else ord = (U(rng) < 0.15 && orders[i] >= 1000) ? withSpaces((long)orders[i]) : to_string((long)orders[i]);
        ostringstream rv;
        rv << fixed << setprecision(2) << revenue[i];
        string rev = rv.str();
        if (U(rng) < 0.10) {  // текстовий формат «1 523 410,50»
            string ip = withSpaces((long)revenue[i]);
            long cents = (long)llround((revenue[i] - floor(revenue[i])) * 100);
            ostringstream c; c << ip << ',' << setfill('0') << setw(2) << cents;
            rev = c.str();
        }
        lines.push_back(date + ";" + to_string((long)sessions[i]) + ";" + ord + ";" + rev);
    }
    for (int k = 0; k < 8; k++) lines.push_back(lines[(size_t)(U(rng) * lines.size())]);  // дублікати рядків

    ofstream f(path);
    f << "date;sessions;orders;revenue_uah\n";
    for (auto& l : lines) f << l << "\n";
    cout << "Створено " << path << ": " << lines.size() << " рядків (разом із дублікатами)\n";
}

// ---------- Крок 2. Читання та підготовка даних ----------
struct Raw { long z; double sessions, orders, revenue; };

double parseNum(string s, int& textFmt) {
    s.erase(remove(s.begin(), s.end(), '\r'), s.end());
    if (s.empty() || s == "NA") return NAN_VAL;
    bool hadSpaceOrComma = s.find(' ') != string::npos || s.find(',') != string::npos;
    string t;
    for (char c : s) if (c != ' ') t += (c == ',' ? '.' : c);
    try { double v = stod(t); if (hadSpaceOrComma) textFmt++; return v; } catch (...) { return NAN_VAL; }
}
bool parseDate(const string& s, long& z, int& dotFmt) {
    int y, m, d;
    if (s.find('.') != string::npos) {
        if (sscanf(s.c_str(), "%d.%d.%d", &d, &m, &y) != 3) return false;
        dotFmt++;
    } else if (sscanf(s.c_str(), "%d-%d-%d", &y, &m, &d) != 3) return false;
    z = daysFromCivil(y, m, d);
    return true;
}

struct Clean {
    vector<double> orders, ordersRaw, revenue;  // ряди на повному календарі
    vector<int> flag;                            // 0 ок, 1 пропуск, 2 збій (0), 3 викид
};

double localMedianExcluding(const vector<double>& v, int i, int w) {
    vector<double> a;
    for (int j = max(0, i - w); j <= min((int)v.size() - 1, i + w); j++)
        if (j != i && !isNA(v[j]) && v[j] > 0) a.push_back(v[j]);
    if (a.empty()) return NAN_VAL;
    sort(a.begin(), a.end());
    return a[a.size() / 2];
}

Clean prepare(const string& path) {
    ifstream f(path);
    if (!f) { cerr << "Немає файлу " << path << ". Запустіть: ./practical12 generate\n"; exit(1); }
    string line; getline(f, line);
    vector<Raw> rows; int badDates = 0, dotFmt = 0, textNum = 0;
    while (getline(f, line)) {
        if (line.empty()) continue;
        vector<string> p; stringstream ss(line); string item;
        while (getline(ss, item, ';')) p.push_back(item);
        if (p.size() < 4) { badDates++; continue; }
        long z; if (!parseDate(p[0], z, dotFmt)) { badDates++; continue; }
        rows.push_back({z, parseNum(p[1], textNum), parseNum(p[2], textNum), parseNum(p[3], textNum)});
    }
    cout << "=== 2. Підготовка даних ===\n";
    cout << "Прочитано рядків: " << rows.size() << " | не розпізнано: " << badDates << "\n";
    cout << "Дат у форматі ДД.ММ.РРРР: " << dotFmt << " | числових полів із пробілами/комою: " << textNum << "\n";

    map<long, Raw> byDate; int dups = 0;
    for (auto& r : rows) { if (byDate.count(r.z)) dups++; else byDate[r.z] = r; }
    cout << "Дублікатів (повторів дати) видалено: " << dups << "\n";

    int n = (int)(HIST_END - START + 1);
    Clean c; c.orders.assign(n, NAN_VAL); c.ordersRaw.assign(n, NAN_VAL); c.revenue.assign(n, NAN_VAL); c.flag.assign(n, 0);
    int missingDays = 0, missingVals = 0;
    for (int i = 0; i < n; i++) {
        auto it = byDate.find(START + i);
        if (it == byDate.end()) { missingDays++; c.flag[i] = 1; continue; }
        c.ordersRaw[i] = it->second.orders; c.orders[i] = it->second.orders; c.revenue[i] = it->second.revenue;
        if (isNA(it->second.orders)) { missingVals++; c.flag[i] = 1; }
    }
    cout << "Відсутніх днів у календарі: " << missingDays << " | пропусків у полі orders: " << missingVals << "\n";

    int zeros = 0, spikes = 0;
    for (int i = 0; i < n; i++) if (!isNA(c.orders[i]) && c.orders[i] == 0) { c.orders[i] = NAN_VAL; c.revenue[i] = NAN_VAL; c.flag[i] = 2; zeros++; }
    vector<int> spikeIdx;
    for (int i = 0; i < n; i++) {
        if (isNA(c.orders[i])) continue;
        double med = localMedianExcluding(c.orders, i, 7);
        if (!isNA(med) && c.orders[i] > 3.5 * med) spikeIdx.push_back(i);
    }
    for (int i : spikeIdx) { c.orders[i] = NAN_VAL; c.revenue[i] = NAN_VAL; c.flag[i] = 3; spikes++; }
    cout << "Збої (orders = 0): " << zeros << " | різкі викиди (> 3,5 локальних медіан): " << spikes << "\n";

    int imputed = 0;
    vector<double> filled = c.orders;
    for (int i = 0; i < n; i++) {
        if (!isNA(c.orders[i])) continue;
        // Беремо значення того самого дня тижня за ±1 і ±2 тижні та їх медіану:
        // медіана не дає акційному тижню «забруднити» сусідній день.
        vector<double> cand;
        for (int k : {-14, -7, 7, 14}) {
            int j = i + k;
            if (j >= 0 && j < n && !isNA(c.orders[j])) cand.push_back(c.orders[j]);
        }
        if (cand.empty()) { filled[i] = 1000; imputed++; continue; }  // у цих даних не трапляється
        sort(cand.begin(), cand.end());
        size_t m = cand.size();
        filled[i] = (m % 2) ? cand[m / 2] : (cand[m / 2 - 1] + cand[m / 2]) / 2;
        imputed++;
    }
    c.orders = filled;
    cout << "Заповнено значень (медіана того самого дня тижня за ±1 і ±2 тижні): " << imputed << "\n\n";
    return c;
}

// ---------- Крок 3–4. Модель: ознаки та метод найменших квадратів ----------
const int P = 14;
vector<double> features(long z) {
    int y, m, d; civilFromDays(z, y, m, d);
    double doy = (double)(z - daysFromCivil(y, 1, 1) + 1);
    vector<double> x(P, 0.0);
    x[0] = 1.0;
    x[1] = (double)(z - START) / 365.0;                       // тренд (роки)
    int wd = weekdayMon0(z);
    if (wd > 0) x[1 + wd] = 1.0;                              // дні тижня (понеділок — базовий)
    double w = 2 * PI * doy / 365.25;
    x[8] = sin(w); x[9] = cos(w); x[10] = sin(2 * w); x[11] = cos(2 * w);  // річна сезонність
    x[12] = inBlackFridayWindow(z) ? 1.0 : 0.0;               // акція «Чорна п'ятниця»
    x[13] = inNewYearSeason(z) ? 1.0 : 0.0;                   // новорічний сезон
    return x;
}

vector<double> solve(vector<vector<double>> A, vector<double> b) {  // метод Гаусса з вибором головного елемента
    int n = (int)b.size();
    for (int c = 0; c < n; c++) {
        int piv = c;
        for (int r = c + 1; r < n; r++) if (fabs(A[r][c]) > fabs(A[piv][c])) piv = r;
        swap(A[c], A[piv]); swap(b[c], b[piv]);
        for (int r = c + 1; r < n; r++) {
            double k = A[r][c] / A[c][c];
            for (int j = c; j < n; j++) A[r][j] -= k * A[c][j];
            b[r] -= k * b[c];
        }
    }
    vector<double> x(n);
    for (int i = n - 1; i >= 0; i--) {
        double s = b[i];
        for (int j = i + 1; j < n; j++) s -= A[i][j] * x[j];
        x[i] = s / A[i][i];
    }
    return x;
}

struct Model { vector<double> beta; double sigma; };

Model fit(const vector<double>& orders, int trainEnd) {  // навчання на індексах 0..trainEnd
    vector<vector<double>> XtX(P, vector<double>(P, 0.0));
    vector<double> Xty(P, 0.0);
    int n = trainEnd + 1;
    for (int i = 0; i < n; i++) {
        vector<double> x = features(START + i);
        double y = log(orders[i]);
        for (int a = 0; a < P; a++) { Xty[a] += x[a] * y; for (int b = 0; b < P; b++) XtX[a][b] += x[a] * x[b]; }
    }
    for (int a = 1; a < P; a++) XtX[a][a] += 1e-9;
    Model m; m.beta = solve(XtX, Xty);
    double sse = 0;
    for (int i = 0; i < n; i++) {
        vector<double> x = features(START + i); double pr = 0;
        for (int a = 0; a < P; a++) pr += m.beta[a] * x[a];
        double e = log(orders[i]) - pr; sse += e * e;
    }
    m.sigma = sqrt(sse / (n - P));
    return m;
}
double predictLog(const Model& m, long z) {
    vector<double> x = features(z); double s = 0;
    for (int a = 0; a < P; a++) s += m.beta[a] * x[a];
    return s;
}

// ---------- Крок 5–6. Оцінювання якості (бектест) ----------
struct Metrics { double mae, rmse, mape, bias, coverage; };
Metrics calc(const vector<double>& act, const vector<double>& pr, const vector<double>& lo, const vector<double>& hi) {
    double ae = 0, se = 0, pe = 0, be = 0; int cov = 0, n = (int)act.size();
    for (int i = 0; i < n; i++) {
        double e = pr[i] - act[i]; ae += fabs(e); se += e * e; pe += fabs(e) / act[i]; be += e;
        if (!lo.empty() && act[i] >= lo[i] && act[i] <= hi[i]) cov++;
    }
    return {ae / n, sqrt(se / n), 100 * pe / n, be / n, lo.empty() ? NAN_VAL : 100.0 * cov / n};
}

void backtest(const string& title, const vector<double>& orders, int trainEnd, int horizon, const string& csv) {
    Model m = fit(orders, trainEnd);
    vector<double> act, mod, base, lo, hi;
    ofstream f(csv); f << "date;actual;model;baseline;lo;hi\n";
    for (int h = 0; h < horizon; h++) {
        int i = trainEnd + 1 + h; long z = START + i;
        double mu = predictLog(m, z);
        double pm = exp(mu), l = exp(mu - 1.96 * m.sigma), u = exp(mu + 1.96 * m.sigma);
        double pb = orders[i - 7 * (h / 7 + 1)];  // той самий день тижня в останньому відомому тижні
        act.push_back(orders[i]); mod.push_back(pm); base.push_back(pb); lo.push_back(l); hi.push_back(u);
        f << isoDate(z) << ";" << orders[i] << ";" << fixed << setprecision(1) << pm << ";" << pb << ";" << l << ";" << u << "\n";
    }
    Metrics a = calc(act, mod, lo, hi), b = calc(act, base, {}, {});
    cout << title << " (навчання до " << isoDate(START + trainEnd) << ", прогноз " << horizon << " дн.)\n";
    cout << fixed << setprecision(1)
         << "  Модель:  MAE=" << a.mae << "  RMSE=" << a.rmse << "  MAPE=" << a.mape << "%  зсув=" << a.bias << "  95%-інтервал покрив " << a.coverage << "% днів\n"
         << "  Базовий: MAE=" << b.mae << "  RMSE=" << b.rmse << "  MAPE=" << b.mape << "%  зсув=" << b.bias << "\n";
}

int main(int argc, char** argv) {
    filesystem::create_directories("data");    // папки для даних і результатів
    filesystem::create_directories("output");
    string mode = argc > 1 ? argv[1] : "all";
    string rawPath = "data/orders_raw.csv";
    if (mode == "generate" || (mode == "all" && !ifstream(rawPath))) { generateRaw(rawPath); }
    if (mode == "generate") return 0;

    cout << "=== 1. Набір даних ===\nФайл: " << rawPath << " | період: " << isoDate(START) << " – " << isoDate(HIST_END)
         << " (" << (HIST_END - START + 1) << " днів)\n\n";
    Clean c = prepare(rawPath);
    int n = (int)c.orders.size();

    { ofstream f("output/history_clean.csv"); f << "date;orders_raw;orders_clean;flag\n";
      for (int i = 0; i < n; i++) f << isoDate(START + i) << ";" << (isNA(c.ordersRaw[i]) ? "" : to_string((long)c.ordersRaw[i])) << ";" << (long)c.orders[i] << ";" << c.flag[i] << "\n"; }

    cout << "=== 3–5. Модель і перевірка якості ===\n";
    backtest("Перевірка A: звичайний період", c.orders, n - 1 - 56, 56, "output/backtest_regular.csv");
    int idx = (int)(daysFromCivil(2025, 11, 16) - START);
    backtest("Перевірка B: «Чорна п'ятниця» 2025", c.orders, idx, 28, "output/backtest_blackfriday.csv");

    Model m = fit(c.orders, n - 1);
    cout << "\nКоефіцієнти фінальної моделі (на всіх даних), перетворені в множники:\n" << fixed << setprecision(3);
    cout << "  річне зростання: x" << exp(m.beta[1]) << "  (істинне " << TRUE_GROWTH << ")\n";
    const char* names[7] = {"Пн", "Вт", "Ср", "Чт", "Пт", "Сб", "Нд"};
    for (int d = 1; d < 7; d++) cout << "  " << names[d] << " відносно Пн: x" << exp(m.beta[1 + d]) << "  (істинне " << TRUE_WD[d] / TRUE_WD[0] << ")\n";
    cout << "  тиждень «Чорної п'ятниці»: x" << exp(m.beta[12]) << "  (істинне " << TRUE_BF << ")\n";
    cout << "  новорічний сезон 15–31.12: x" << exp(m.beta[13]) << "  (істинне " << TRUE_NY << ")\n";
    cout << "  залишкове відхилення в лог-шкалі: " << m.sigma << "  (істинний шум " << NOISE << ")\n\n";

    cout << "=== 6. Прогноз на " << HORIZON << " днів ===\n";
    vector<double> checks;
    for (int i = 0; i < n; i++) if (c.flag[i] == 0 && c.revenue[i] > 0 && c.orders[i] > 0) checks.push_back(c.revenue[i] / c.orders[i]);
    sort(checks.begin(), checks.end());
    double medCheck = checks[checks.size() / 2];
    ofstream f("output/forecast.csv"); f << "date;weekday;forecast;lo;hi;black_friday_window\n";
    cout << "Дата        День  Прогноз   95% інтервал\n" << fixed << setprecision(0);
    double weekSum[4] = {0, 0, 0, 0};
    for (int h = 0; h < HORIZON; h++) {
        long z = HIST_END + 1 + h; double mu = predictLog(m, z);
        double pm = exp(mu), lo = exp(mu - 1.96 * m.sigma), hi = exp(mu + 1.96 * m.sigma);
        weekSum[h / 7] += pm;
        cout << isoDate(z) << "  " << names[weekdayMon0(z)] << "   " << setw(6) << pm << "   " << setw(6) << lo << " – " << setw(6) << hi << (inBlackFridayWindow(z) ? "  <- акція" : "") << "\n";
        f << isoDate(z) << ";" << names[weekdayMon0(z)] << ";" << pm << ";" << lo << ";" << hi << ";" << (inBlackFridayWindow(z) ? 1 : 0) << "\n";
    }
    cout << "\nСума прогнозу за тижні: ";
    for (int w = 0; w < 4; w++) cout << "тиждень " << w + 1 << " = " << weekSum[w] << (w < 3 ? "; " : "\n");
    long bf = blackFriday(2026);
    double bfOrders = exp(predictLog(m, bf));
    cout << "Чорна п'ятниця " << isoDate(bf) << ": прогноз " << bfOrders << " замовлень, орієнтовна виручка "
         << bfOrders * medCheck << " грн (медіанний середній чек " << medCheck << " грн)\n";
    return 0;
}
