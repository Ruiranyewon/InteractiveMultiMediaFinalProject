import { NextResponse } from "next/server";
import { supabase } from "@/lib/supabase";

// Unreal (Hill sky) polls this endpoint every few seconds. GET route handlers are dynamic
// by default here (cacheComponents), and no-store keeps proxies from caching the list.

export async function GET() {
  const { data, error } = await supabase
    .from("stars")
    .select("id, star_name, x, y, color, size, message, created_at")
    .order("created_at", { ascending: true });

  if (error) {
    return NextResponse.json(
      { error: "별 데이터를 불러오지 못했어요." },
      { status: 500, headers: { "Cache-Control": "no-store" } }
    );
  }

  return NextResponse.json(data, { headers: { "Cache-Control": "no-store" } });
}
