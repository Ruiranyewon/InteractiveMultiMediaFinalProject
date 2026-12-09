import { NextResponse } from "next/server";
import { supabase } from "@/lib/supabase";

export async function GET() {
  const { data, error } = await supabase
    .from("stars")
    .select("id, star_name, x, y, color, size, created_at")
    .order("created_at", { ascending: true });

  if (error) {
    return NextResponse.json(
      { error: "별 데이터를 불러오지 못했어요." },
      { status: 500 }
    );
  }

  return NextResponse.json(data);
}