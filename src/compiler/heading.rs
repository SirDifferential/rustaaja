use crate::project::profile::{Headings, NumberFormat};

fn english(mut n: usize) -> String {
    const SMALL: [&str; 20] = [
        "Zero",
        "One",
        "Two",
        "Three",
        "Four",
        "Five",
        "Six",
        "Seven",
        "Eight",
        "Nine",
        "Ten",
        "Eleven",
        "Twelve",
        "Thirteen",
        "Fourteen",
        "Fifteen",
        "Sixteen",
        "Seventeen",
        "Eighteen",
        "Nineteen",
    ];
    const TENS: [&str; 10] = [
        "", "", "Twenty", "Thirty", "Forty", "Fifty", "Sixty", "Seventy", "Eighty", "Ninety",
    ];
    if n < 20 {
        return SMALL[n].into();
    }
    if n < 100 {
        let mut tens = TENS[n / 10].to_owned();
        if n % 10 != 0 {
            tens.push('-');
            tens.push_str(SMALL[n % 10]);
        }
        return tens;
    }
    if n < 1000 {
        let mut hundreds = format!("{} Hundred", SMALL[n / 100]);
        if n % 100 != 0 {
            hundreds.push(' ');
            hundreds.push_str(&english(n % 100));
        }
        return hundreds;
    }
    let mut groups = vec![];
    for scale in [
        "",
        " Thousand",
        " Million",
        " Billion",
        " Trillion",
        " Quadrillion",
        " Quintillion",
    ] {
        if n % 1000 != 0 {
            groups.push(format!("{}{scale}", english(n % 1000)))
        }
        n /= 1000;
        if n == 0 {
            break;
        }
    }
    groups.reverse();
    groups.join(" ")
}

pub(super) fn label(headings: &Headings, number: Option<usize>, title: Option<&str>) -> String {
    let Some(number) = number else {
        return title.unwrap().to_owned();
    };
    let rendered = match headings.chapter_number_format.unwrap() {
        NumberFormat::EnglishWords => english(number),
        NumberFormat::Decimal => number.to_string(),
    };
    let mut label = format!("{} {rendered}", headings.chapter_label.as_ref().unwrap());
    if let Some(title) = title {
        label.push_str(headings.title_separator.as_ref().unwrap());
        label.push_str(title);
    }
    label
}

#[test]
fn cardinal_groups() {
    assert_eq!(english(21), "Twenty-One");
    assert_eq!(english(1_000_142), "One Million One Hundred Forty-Two");
}
