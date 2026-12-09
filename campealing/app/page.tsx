
"use client";

import { useEffect, useState } from "react";
import { supabase } from "@/lib/supabase";

type Star = {
  id: string;
  name: string;
  color: string;
  size: number;
  x: number;
  y: number;
  message?: string | null;
};

const colors = [
  { value: "#B9D9FF", name: "아이스 블루" },
  { value: "#D6C5FF", name: "라벤더" },
  { value: "#FFE6AC", name: "스타 골드" },
  { value: "#FFBFD5", name: "핑크" },
  { value: "#B5E8D5", name: "민트" },
];

const backgroundStars = Array.from({ length: 65 }, (_, i) => ({
  left: `${(i * 137.5 + 13) % 100}%`,
  top: `${(i * 73.7 + 9) % 100}%`,
  opacity: 0.25 + (i % 5) * 0.13,
  size: i % 8 === 0 ? 3 : 2,
}));

export default function Home() {
  const [stars, setStars] = useState<Star[]>([]);
  const [name, setName] = useState("");
  const [starMessage, setStarMessage] = useState("");
  const [color, setColor] = useState("#B9D9FF");
  const [size, setSize] = useState(5);
  const [position, setPosition] = useState<{ x: number; y: number } | null>(null);
  const [loading, setLoading] = useState(true);
  const [saving, setSaving] = useState(false);
  const [message, setMessage] = useState("");

  // 저장된 별 불러오기
  useEffect(() => {
    const loadStars = async () => {
      const { data, error } = await supabase
        .from("stars")
        .select("*")
        .order("created_at", { ascending: true });

      if (error) {
        setMessage("별 정보를 불러오지 못했어요. 잠시 후 다시 시도해 주세요.");
        console.error(error);
      } else {
        setStars(
          (data ?? []).map((item) => ({
            id: item.id,
            name: item.star_name,
            color: item.color,
            size: item.size,
            x: item.x,
            y: item.y,
            message: item.message ?? "",
          }))
        );
      }

      setLoading(false);
    };

    loadStars();
  }, []);

  const placeStar = (e: React.PointerEvent<HTMLDivElement>) => {
    const rect = e.currentTarget.getBoundingClientRect();
    const x = ((e.clientX - rect.left) / rect.width) * 100;
    const y = ((e.clientY - rect.top) / rect.height) * 100;
    setPosition({ x, y });
  };

  // 별을 데이터베이스에 저장
  const saveStar = async () => {
    if (!position || !name.trim() || saving) return;

    setSaving(true);
    setMessage("");

    const { data, error } = await supabase
      .from("stars")
      .insert({
        star_name: name.trim(),
        color,
        size,
        x: position.x,
        y: position.y,
        message: starMessage.trim() || null,
      })
      .select()
      .single();

    if (error) {
      console.error(error);
      setMessage("별 등록에 실패했어요. 다시 시도해 주세요.");
    } else {
      const newStar: Star = {
        id: data.id,
        name: data.star_name,
        color: data.color,
        size: data.size,
        x: data.x,
        y: data.y,
        message: data.message ?? "",
      };

      setStars((prev) => [...prev, newStar]);
      setName("");
      setStarMessage("");
      setPosition(null);
      setMessage("새로운 별이 밤하늘에 등록되었어요!");
    }

    setSaving(false);
  };

  return (
    <main className="min-h-screen bg-[#080C20] text-white">
      <div className="mx-auto min-h-screen max-w-5xl px-5 pb-12 pt-7 sm:px-8">

        <header className="flex items-center justify-between">
          <div>
            <div className="text-xl font-semibold tracking-[0.16em]">
              A Campealing Project<span className="text-[#B9D9FF]"> ✦</span>
            </div>
            <p className="mt-1 text-[10px] tracking-[0.25em] text-slate-500">
              YOUR OWN LITTLE UNIVERSE
            </p>
          </div>
          <div className="rounded-full border border-white/10 bg-white/[0.05] px-4 py-2 text-xs text-slate-300">
            MY STAR
          </div>
        </header>

        <section className="mb-7 mt-12 text-center sm:mb-9 sm:mt-16">
          <div className="mb-4 text-3xl text-[#D6C5FF]">✧</div>
          <h1 className="text-[27px] font-medium tracking-tight sm:text-4xl">
            당신의 별을 만들어 보세요.
          </h1>
          <p className="mt-3 text-sm leading-6 text-slate-400">
            세상에 하나뿐인 당신의 별을
            <br />
            우리의 밤하늘에 남겨보세요.
          </p>
        </section>

        <section className="overflow-hidden rounded-[28px] border border-white/10 bg-[#172442] shadow-2xl shadow-black/30">
          <div className="flex items-center justify-between border-b border-white/[0.07] px-5 py-4">
            <div>
              <p className="text-sm font-medium">별 배치하기</p>
              <p className="mt-1 text-[11px] text-slate-500">
                원하는 위치를 터치해 보세요.
              </p>
            </div>
            <span className="rounded-full bg-white/[0.06] px-3 py-1.5 text-[10px] text-[#B9D9FF]">
              {stars.length} STARS
            </span>
          </div>

          <div
            onPointerDown={placeStar}
            className="relative h-[310px] cursor-crosshair touch-none overflow-hidden sm:h-[390px]"
            style={{
              background:
                "radial-gradient(ellipse at 50% 50%, #263D65 0%, #172442 48%, #0C1425 100%)",
            }}
          >
            {backgroundStars.map((star, i) => (
              <div
                key={i}
                className="pointer-events-none absolute rounded-full bg-white"
                style={{
                  left: star.left,
                  top: star.top,
                  width: star.size,
                  height: star.size,
                  opacity: star.opacity,
                }}
              />
            ))}

            {stars.map((star) => (
              <div
                key={star.id}
                className="pointer-events-none absolute -translate-x-1/2 -translate-y-1/2"
                style={{ left: `${star.x}%`, top: `${star.y}%` }}
              >
                <div
                  className="rounded-full"
                  style={{
                    width: star.size * 3,
                    height: star.size * 3,
                    background: star.color,
                    boxShadow: `0 0 ${star.size * 3}px ${star.color}`,
                  }}
                />
                <p
                  className="mt-2 whitespace-nowrap text-center text-[10px]"
                  style={{ color: star.color }}
                >
                  {star.name}
                </p>
              </div>
            ))}

            {position && (
              <div
                className="pointer-events-none absolute -translate-x-1/2 -translate-y-1/2"
                style={{ left: `${position.x}%`, top: `${position.y}%` }}
              >
                <div
                  className="rounded-full"
                  style={{
                    width: size * 3,
                    height: size * 3,
                    background: color,
                    boxShadow: `0 0 22px ${color}`,
                  }}
                />
                <p
                  className="mt-2 whitespace-nowrap text-center text-[10px]"
                  style={{ color }}
                >
                  {name || "MY STAR"}
                </p>
              </div>
            )}

            {!position && (
              <div className="pointer-events-none absolute inset-0 flex items-center justify-center">
                <div className="text-center">
                  <div className="mb-3 text-3xl text-white/50">✧</div>
                  <p className="text-xs text-slate-400">
                    이곳을 터치해서 별을 놓아보세요.
                  </p>
                </div>
              </div>
            )}
          </div>

          <div className="border-t border-white/[0.07] px-5 py-3 text-center text-[10px] text-slate-500">
            별을 놓을 위치를 선택해 주세요.
          </div>
        </section>

        <section className="mt-6 rounded-[28px] border border-white/10 bg-[#172442] p-5 sm:p-7">
          <div className="mb-6">
            <h2 className="text-base font-medium">나만의 별 설정</h2>
            <p className="mt-1 text-xs text-slate-500">
              당신의 별에 특별한 이름과 색상을 입혀주세요.
            </p>
          </div>

          <div className="mb-6">
            <label className="mb-2 block text-xs text-slate-400">별 이름</label>
            <input
              value={name}
              onChange={(e) => setName(e.target.value)}
              maxLength={20}
              placeholder="별의 이름을 입력해 주세요."
              className="w-full rounded-2xl border border-white/10 bg-white/[0.04] px-4 py-3.5 text-sm text-white outline-none transition placeholder:text-slate-600 focus:border-[#B9D9FF]/60"
            />
            <p className="mt-2 text-right text-[10px] text-slate-600">
              {name.length}/20
            </p>
          </div>
          <div className="mb-6">
            <label className="mb-2 block text-xs text-slate-400">
            별에게 남기는 한마디
            </label>
            <textarea
              value={starMessage}
              onChange={(e) => setStarMessage(e.target.value)}
              maxLength={50}
              rows={2}
              placeholder="별과 함께 남기고 싶은 말을 적어주세요."
              className="w-full resize-none rounded-2xl border border-white/10 bg-white/[0.04] px-4 py-3.5 text-sm text-white outline-none transition placeholder:text-slate-600 focus:border-[#B9D9FF]/60"
            />
            <p className="mt-2 text-right text-[10px] text-slate-600">
              {starMessage.length}/50
            </p>
          </div>

          <div className="mb-6">
            <label className="mb-3 block text-xs text-slate-400">별의 색상</label>
            <div className="flex flex-wrap items-center gap-4">
              {colors.map((item) => (
                <button
                  key={item.value}
                  type="button"
                  onClick={() => setColor(item.value)}
                  aria-label={item.name}
                  title={item.name}
                  className={`flex h-10 w-10 items-center justify-center rounded-full transition ${
                    color === item.value
                      ? "ring-2 ring-white ring-offset-4 ring-offset-[#172442]"
                      : "hover:scale-110"
                  }`}
                  style={{ background: item.value }}
                >
                  {color === item.value && (
                    <span className="text-sm text-[#172033]">✓</span>
                  )}
                </button>
              ))}
            </div>
            <p className="mt-3 text-[11px] text-slate-500">
              {colors.find((item) => item.value === color)?.name}
            </p>
          </div>

          <div className="mb-7">
            <div className="mb-3 flex items-center justify-between">
              <label className="text-xs text-slate-400">별의 크기</label>
              <span className="text-xs text-[#B9D9FF]">
                {size <= 4 ? "작게" : size <= 6 ? "보통" : "크게"}
              </span>
            </div>
            <input
              type="range"
              min="3"
              max="9"
              value={size}
              onChange={(e) => setSize(Number(e.target.value))}
              className="w-full cursor-pointer accent-[#B9D9FF]"
            />
          </div>

          <button
            onClick={saveStar}
            disabled={!position || !name.trim() || saving}
            className="w-full rounded-2xl bg-[#DCE7FF] py-4 text-sm font-semibold text-[#10192B] transition hover:bg-white active:scale-[0.99] disabled:cursor-not-allowed disabled:bg-white/10 disabled:text-slate-500"
          >
            {saving ? "등록 중..." : "✦　내 별 등록하기"}
          </button>

          <p className="mt-3 text-center text-[10px] text-slate-500">
            별을 먼저 배치하고 이름을 입력해 주세요.
          </p>

          {message && (
            <p className="mt-3 text-center text-xs text-[#B9D9FF]">
              {message}
            </p>
          )}
        </section>

        <section className="mt-8">
          <div className="mb-4 flex items-center justify-between">
            <h2 className="text-base font-medium">우리의 밤하늘</h2>
            <span className="text-xs text-slate-500">{stars.length}개</span>
          </div>

          {loading ? (
            <div className="rounded-2xl border border-white/10 py-9 text-center text-xs text-slate-500">
              별을 불러오는 중이에요...
            </div>
          ) : stars.length === 0 ? (
            <div className="rounded-2xl border border-dashed border-white/10 py-9 text-center">
              <div className="mb-2 text-2xl text-slate-600">✧</div>
              <p className="text-xs text-slate-500">
                아직 밤하늘에 등록된 별이 없어요.
              </p>
            </div>
          ) : (
            <div className="space-y-2">
              {stars.map((star) => (
                <div
                  key={star.id}
                  className="flex items-center gap-3 rounded-2xl border border-white/[0.07] bg-white/[0.03] p-4"
                >
                  <div
                    className="h-3 w-3 shrink-0 rounded-full"
                    style={{
                      background: star.color,
                      boxShadow: `0 0 12px ${star.color}`,
                    }}
                  />
                  <div>
                    <p className="text-sm">{star.name}</p>
                    {star.message && (
                      <p className="mt-1 text-xs text-slate-400">{star.message}</p>
                    )}
                    <p className="mt-1 text-[10px] text-slate-500">
                      {star.x.toFixed(1)}%, {star.y.toFixed(1)}%
                    </p>
                  </div>
                </div>
              ))}
            </div>
          )}
        </section>

        <footer className="mt-12 border-t border-white/[0.07] pt-6 text-center">
          <p className="text-xs tracking-[0.2em] text-slate-500">
            A Campealing Project · MODAK · A LITTLE LIGHT IN THE UNIVERSE
          </p>
          <p className="mt-2 text-[10px] text-slate-600">
            당신의 별이 모여 우리의 밤하늘이 됩니다.
          </p>
        </footer>
      </div>
    </main>
  );
}
