use chrono::{DateTime, Datelike, Utc};
use std::io::{self, BufRead};
fn main() {
    for line in io::stdin().lock().lines() {
        let seconds = line.unwrap().parse::<i64>().unwrap();
        let d = DateTime::<Utc>::from_timestamp(seconds, 0).unwrap();
        println!("{} {} {}", d.format("%Y%m%d"), d.ordinal(), d.format("%G%V%u"));
    }
}
