//! Only this step joins blinded model responses with the author's decisions.
use super::{Outcome, Row, VARIANTS, Verdict};
use crate::proofread::review::{Decision, Occurrence};
use serde::Serialize;
use serde_json::{Value, json};
use std::collections::BTreeMap;

#[derive(Default, Serialize)]
struct Counts {
    total: usize,
    judged: usize,
    retained: usize,
    dismissed: usize,
    skipped: usize,
    failed: usize,
}
#[derive(Default, Serialize)]
struct Score {
    correct: Counts,
    false_positive: Counts,
    intentional: Counts,
    undecided: Counts,
    retention_percent: Option<f64>,
    elapsed_ms: u64,
}

impl Score {
    fn record(&mut self, decision: Option<Decision>, row: Option<&Row>) {
        let c = match decision {
            Some(Decision::Correct) => &mut self.correct,
            Some(Decision::FalsePositive) => &mut self.false_positive,
            Some(Decision::Intentional) => &mut self.intentional,
            None => &mut self.undecided,
        };
        c.total += 1;
        if let Some(row) = row {
            self.elapsed_ms += row.elapsed_ms;
        }
        match row.map(|r| &r.outcome) {
            Some(Outcome::Failed { .. }) => c.failed += 1,
            Some(Outcome::Skipped { .. }) => c.skipped += 1,
            verdict => {
                c.judged += 1;
                if matches!(verdict, Some(Outcome::Reviewed { answer }) if matches!(answer.verdict, Verdict::ValidAsWritten))
                {
                    c.dismissed += 1;
                } else {
                    c.retained += 1;
                }
            }
        }
        let genuine = &self.correct;
        self.retention_percent =
            (genuine.judged > 0).then(|| 100.0 * genuine.retained as f64 / genuine.judged as f64);
    }
}

pub(super) fn compare(rows: &[Row], labels: &BTreeMap<Occurrence, Decision>) -> Value {
    let mut comparison = json!({});
    for variant in std::iter::once("baseline").chain(VARIANTS) {
        let mut overall = Score::default();
        let mut paired = Score::default();
        let mut checks = BTreeMap::<_, Score>::new();
        let mut lost = vec![];
        for pair in rows.chunks_exact(VARIANTS.len()) {
            let key = &pair[0].occurrence;
            let decision = labels.get(key).copied();
            // The baseline keeps every original finding, including those without usable source.
            let row = pair.iter().find(|r| r.variant == variant);
            overall.record(decision, row);
            if pair
                .iter()
                .all(|r| matches!(r.outcome, Outcome::Reviewed { .. }))
            {
                paired.record(decision, row);
            }
            checks
                .entry(key.check.as_deref().unwrap_or("mechanical-error"))
                .or_default()
                .record(decision, row);
            if let (Some(Decision::Correct), Some(r)) = (decision, row) {
                if let Outcome::Reviewed { answer } = &r.outcome {
                    if matches!(answer.verdict, Verdict::ValidAsWritten) {
                        lost.push(json!({"occurrence":key,"line":r.line,"column":r.column,
                            "reason":answer.reason,"evidence":answer.evidence}));
                    }
                }
            }
        }
        comparison[variant] =
            json!({"overall":overall,"paired":paired,"checks":checks,"lost":lost});
    }
    comparison
}

pub(super) fn print(comparison: &Value) {
    for variant in std::iter::once("baseline").chain(VARIANTS) {
        let score = &comparison[variant]["overall"];
        let correct = &score["correct"];
        let fp = &score["false_positive"];
        let sum = |field: &str| {
            ["correct", "false_positive", "intentional", "undecided"]
                .iter()
                .map(|k| score[k][field].as_u64().unwrap_or_default())
                .sum::<u64>()
        };
        let retention = score["retention_percent"]
            .as_f64()
            .map(|n| format!("{n:.1}%"))
            .unwrap_or_else(|| "unknown".into());
        println!(
            "{variant:8}  genuine retained {}/{} ({retention})  lost {}  false positives dismissed {}/{}  skipped {}  failed {}",
            correct["retained"],
            correct["judged"],
            correct["dismissed"],
            fp["dismissed"],
            fp["judged"],
            sum("skipped"),
            sum("failed")
        );
        if correct["dismissed"].as_u64().unwrap_or_default() > 0 {
            eprintln!(
                "Warning: {variant} would dismiss genuine findings. Review comparison.{variant}.lost in experiment.json."
            );
        }
    }
}
