# Побудова графіків за результатами practical12.cpp (файли з папки output/).
# Запуск: python3 plot_results.py   (потрібні pandas і matplotlib)
import pandas as pd
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

rd = lambda f: pd.read_csv(f, sep=";", parse_dates=["date"])
hist = rd("output/history_clean.csv")
reg, bf, fc = rd("output/backtest_regular.csv"), rd("output/backtest_blackfriday.csv"), rd("output/forecast.csv")
plt.rcParams.update({"font.size": 11, "axes.grid": True, "grid.alpha": 0.3})

# Рис. 1. Дані до й після очищення
fig, ax = plt.subplots(figsize=(11, 4.6))
ax.plot(hist["date"], hist["orders_clean"], color="#1f4e9c", lw=1, label="після очищення")
for flag, name, col, mk in [(1, "пропуск або відсутній день (заповнено)", "#f9a825", "o"), (2, "збій: orders = 0 (заповнено)", "#d32f2f", "s"), (3, "різкий викид ×8 (замінено)", "#7b1fa2", "^")]:
    s = hist[hist["flag"] == flag]
    ax.scatter(s["date"], s["orders_clean"], color=col, marker=mk, s=38, zorder=3, label=f"{name}: {len(s)}")
raw_spikes = hist[hist["flag"] == 3]
ax.scatter(raw_spikes["date"], raw_spikes["orders_raw"], color="#7b1fa2", marker="x", s=50, zorder=3, label="значення викидів до очищення")
ax.set_ylabel("замовлень за день"); ax.set_title("Щоденна кількість замовлень: виявлені проблеми й очищення"); ax.legend(fontsize=9, loc="upper left")
fig.tight_layout(); fig.savefig("output/fig1_cleaning.png", dpi=170); plt.close(fig)

# Рис. 2. Перевірка якості (бектест)
fig, axs = plt.subplots(1, 2, figsize=(12, 4.4))
for ax, d, ttl in [(axs[0], reg, "A: звичайний період (56 днів)"), (axs[1], bf, "B: «Чорна п'ятниця» 2025 (28 днів)")]:
    ax.fill_between(d["date"], d["lo"], d["hi"], color="#90caf9", alpha=0.45, label="95%-інтервал")
    ax.plot(d["date"], d["actual"], color="black", lw=1.6, label="факт")
    ax.plot(d["date"], d["model"], color="#1f4e9c", lw=1.6, label="модель")
    ax.plot(d["date"], d["baseline"], color="#d32f2f", lw=1.3, ls="--", label="базовий (останній тиждень)")
    ax.set_title(ttl); ax.tick_params(axis="x", rotation=30)
axs[0].set_ylabel("замовлень за день"); axs[0].legend(fontsize=9)
fig.tight_layout(); fig.savefig("output/fig2_backtest.png", dpi=170); plt.close(fig)

# Рис. 3. Прогноз
last = hist.tail(70)
fig, ax = plt.subplots(figsize=(11, 4.6))
ax.plot(last["date"], last["orders_clean"], color="black", lw=1.5, label="історія")
ax.fill_between(fc["date"], fc["lo"], fc["hi"], color="#90caf9", alpha=0.45, label="95%-інтервал")
ax.plot(fc["date"], fc["forecast"], color="#1f4e9c", lw=2, label="прогноз")
w = fc[fc["black_friday_window"] == 1]
ax.axvspan(w["date"].min(), w["date"].max(), color="#ffcdd2", alpha=0.5, label="тиждень «Чорної п'ятниці»")
ax.set_ylabel("замовлень за день"); ax.set_title("Прогноз кількості замовлень на 28 днів"); ax.legend(fontsize=9, loc="upper left")
fig.tight_layout(); fig.savefig("output/fig3_forecast.png", dpi=170); plt.close(fig)
print("графіки збережено в output/")
