
"use client";

import { useEffect, useState } from "react";
import { supabase } from "@/lib/supabase";

type Star = {
  id: string;
  name: string;
  x: number;
  y: number;
  color: string;
  size: number;
  message?: string | null;
};

export default function SkyPage() {
  const [stars, setStars] = useState<Star[]>([]);
  const [selectedStar, setSelectedStar] = useState<string | null>(null);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState("");

  useEffect(() => {
    async function loadStars() {
      const { data, error } = await supabase
        .from("stars")
        .select("*")
        .order("created_at", { ascending: true });

    console.log("별 데이터 갱신:", new Date().toLocaleTimeString(), data?.length);
    console.log("별 메시지 확인:", data?.map((star) => ({
      name: star.star_name,
      message: star.message,
    })));

      if (error) {
        setError("별을 불러오지 못했어요.");
        setLoading(false);
        return;
      }

      setStars(
        (data ?? []).map((star) => ({
          id: star.id,
          name: star.star_name,
          x: star.x,
          y: star.y,
          color: star.color,
          size: star.size,
          message: star.message ?? "",
        }))
      );

      setLoading(false);
    }

    loadStars();
    const interval = setInterval(loadStars, 5000);

    return () => clearInterval(interval);
  }, []);

  return (
    <main className="relative min-h-screen overflow-hidden bg-[#080D20] text-white">
      <div className="pointer-events-none absolute inset-0 bg-[radial-gradient(ellipse_at_50%_45%,#18264a_0%,#0b1229_48%,#050914_100%)]" />

      <div className="pointer-events-none absolute inset-0">
        {Array.from({ length: 90 }).map((_, i) => (
          <span
            key={i}
            className="absolute rounded-full bg-white"
            style={{
              left: `${(i * 37.7) % 100}%`,
              top: `${(i * 61.3) % 100}%`,
              width: i % 5 === 0 ? 2 : 1,
              height: i % 5 === 0 ? 2 : 1,
              opacity: 0.2 + (i % 6) * 0.1,
            }}
          />
        ))}
      </div>

      <section className="relative mx-auto flex min-h-screen w-full max-w-5xl flex-col px-6 py-12">
        <header className="text-center">
          <p className="text-xs tracking-[0.35em] text-blue-200/60">
            COMPEALING PROJECT
          </p>
          <h1 className="mt-5 text-3xl font-light tracking-[0.15em] sm:text-5xl">
            Our Little Universe
          </h1>
          <p className="mt-4 text-sm text-slate-300/70">
            우리가 함께 만든 작은 우주
          </p>
        </header>

        <div className="mt-12 flex items-center justify-between border-b border-white/10 pb-4">
          <span className="text-sm text-slate-300">우리의 밤하늘</span>
          <span className="text-sm text-blue-100">
            {stars.length} STARS
          </span>
        </div>

        <div className="relative mt-6 min-h-[480px] flex-1 overflow-hidden rounded-[28px] border border-white/10 bg-white/[0.025] shadow-2xl shadow-black/20">
          {loading ? (
            <p className="absolute inset-0 grid place-items-center text-sm text-slate-400">
              별빛을 모으는 중...
            </p>
          ) : error ? (
            <p className="absolute inset-0 grid place-items-center text-sm text-rose-300">
              {error}
            </p>
          ) : stars.length === 0 ? (
            <p className="absolute inset-0 grid place-items-center text-sm text-slate-400">
              아직 이 밤하늘에 별이 없어요.
            </p>
          ) : (
            stars.map((star) => (
              <div
                key={star.id}
                className="group absolute cursor-pointer"
                onClick={() =>
                    setSelectedStar(selectedStar === star.id ? null : star.id)
                }
                style={{
                  left: `${star.x}%`,
                  top: `${star.y}%`,
                  transform: "translate(-50%, -50%)",
                }}
              >
                <div
                  className="star-twinkle rounded-full transition-transform duration-300 group-hover:scale-150"
                    style={{
                      width: `${star.size * 2.5}px`,
                      height: `${star.size * 2.5}px`,
                      backgroundColor: star.color,
                      boxShadow: `0 0 10px ${star.color}, 0 0 24px ${star.color}80`,
                      animationDuration: `${2 + (star.id.charCodeAt(0) % 30) / 10}s`,
                      animationDelay: `-${(star.id.charCodeAt(1) % 25) / 10}s`,
                    }}
                />
                <div
                    className={`pointer-events-none absolute left-1/2 top-full mt-3 -translate-x-1/2 whitespace-nowrap rounded-full border border-white/10 bg-[#111a33]/90 px-3 py-1 text-[11px] text-white shadow-lg transition-opacity ${
                        selectedStar === star.id
                            ? "opacity-100"
                            : "opacity-0 group-hover:opacity-100"
                }`}
            >
                {star.name}
                {star.message && (
                  <p className="mt-1 text-[10px] text-blue-100/70">
                    {star.message}
                  </p>
                )}
                </div>
              </div>
            ))
          )}
        </div>

        <footer className="mt-6 text-center text-xs text-slate-500">
          A LITTLE LIGHT IN THE UNIVERSE · MODAK
        </footer>
      </section>
    </main>
  );
}
