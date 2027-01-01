//! Single-use loopback Responses fixture. Never proxy or log request bodies.
use super::Result;
use serde_json::{Value, json};
use std::io::{BufRead, BufReader, Read, Write};
use std::net::TcpStream;
use std::time::Duration;

pub fn respond(mut stream: TcpStream, answer: &str, data: &str, schema: &Value) -> Result<bool> {
    stream.set_read_timeout(Some(Duration::from_secs(3)))?;
    stream.set_write_timeout(Some(Duration::from_secs(3)))?;
    let mut reader = BufReader::new((&stream).take(512 * 1024));
    let mut lines = reader.by_ref().lines();
    let route = lines.next().ok_or("no HTTP request")??;
    if !route.starts_with("POST /v1/responses ") {
        return Err("unexpected HTTP route".into());
    }
    let mut size = None;
    let mut auth = false;
    for line in lines {
        let line = line?;
        if line.is_empty() {
            break;
        }
        if let Some((name, n)) = line.split_once(':') {
            if name.eq_ignore_ascii_case("authorization") {
                auth = n.trim() == "Bearer synthetic-only";
            }
            if name.eq_ignore_ascii_case("content-length") {
                size = Some(n.trim().parse::<usize>()?);
            }
        }
    }
    let mut body = vec![
        0;
        size.filter(|n| *n <= 512 * 1024)
            .ok_or("invalid body length")?
    ];
    reader.read_exact(&mut body)?;
    let req: Value = serde_json::from_slice(&body)?;
    let tools = req["tools"]
        .as_array()
        .ok_or("missing tools")?
        .iter()
        .map(|t| {
            t["name"]
                .as_str()
                .or_else(|| t["type"].as_str())
                .unwrap_or("unknown")
                .to_string()
        })
        .collect::<Vec<_>>();
    let input = req["input"].to_string();
    let decoded = req["input"]
        .as_array()
        .ok_or("missing input")?
        .iter()
        .flat_map(|i| i["content"].as_array().into_iter().flatten())
        .filter_map(|c| c["text"].as_str())
        .collect::<Vec<_>>()
        .join("\n");
    if !decoded.contains(data)
        || !decoded.contains(super::PROMPT)
        || !auth
        || req["text"]["format"]["schema"] != *schema
        || req["text"]["format"]["type"] != "json_schema"
        || [
            "protected-canary",
            "instruction-canary",
            "/work/",
            "/etc/codex",
            "synthetic-only",
        ]
        .iter()
        .any(|s| input.contains(s))
    {
        return Err("unexpected request context".into());
    }
    let skills = input.contains("skill-creator");
    let extra = skills || !tools.is_empty();
    println!(
        "Advertised tools = {}, message_user = {}, system skills = {}",
        tools.len(),
        tools.iter().any(|s| s == "message_user"),
        skills
    );
    let item = json!({"id":"msg_test","type":"message","role":"assistant","status":"completed","content":[{"type":"output_text","text":answer,"annotations":[]}]});
    let events = [
        json!({"type":"response.created","response":{"id":"resp_test","status":"in_progress"}}),
        json!({"type":"response.output_item.done","output_index":0,"item":item}),
        json!({"type":"response.completed","response":{"id":"resp_test","status":"completed","output":[item],"usage":{"input_tokens":10,"output_tokens":10,"total_tokens":20}}}),
    ];
    use std::fmt::Write as _;
    let mut response = String::new();
    for e in events {
        write!(
            response,
            "event: {}\ndata: {e}\n\n",
            e["type"].as_str().unwrap()
        )?;
    }
    write!(
        stream,
        "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{response}",
        response.len()
    )?;
    Ok(extra)
}
