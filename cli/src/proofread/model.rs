use super::{
    Options, Project, Result, Status, catalogue,
    config::{external, workers},
    inference, overnight,
    report::{self, Report, Scene},
    server::{Server, Worker},
    source,
};
use std::path::Path;

// Keep at most one model resident. One fresh process retry per run handles a
// transient worker failure without looping on a bad installation.
#[derive(Default)]
struct Session {
    server: Option<Server>,
    restarted: bool,
}

impl Session {
    fn request<T>(
        &mut self,
        worker: &Worker,
        report: &mut Report,
        mut call: impl FnMut(&mut Server) -> Result<T>,
    ) -> Result<T> {
        loop {
            if self.server.is_none() {
                self.server = Some(Server::start(worker)?);
            }
            let server = self.server.as_mut().unwrap();
            let reply = call(server);
            report.peak_worker_kib = report.peak_worker_kib.max(server.peak_kib());
            match reply {
                Err(error) if !self.restarted => {
                    self.server = None;
                    self.restarted = true;
                    eprintln!("Restarting worker after {error}");
                    report.recoveries.push(error);
                    report.save()?;
                }
                other => return other,
            }
        }
    }
}

fn sweep(project: &Project, report: &mut Report, screen: &Worker, verify: &Worker) -> Result<()> {
    let pass = match report.groups.as_slice() {
        [group] if group.len() == 1 => Some(group[0]),
        _ => None,
    };
    let mut worker = Session::default();
    for index in 0..report.scenes.len() {
        for group in report.scenes[index].groups_done..report.groups.len() {
            let checks = report.groups[group].clone();
            let scene = &mut report.scenes[index];
            if scene.error.is_some() {
                break;
            }
            let doc = match scene.read(project) {
                Ok(doc) => doc,
                Err(error) => {
                    scene.invalidate(error);
                    break;
                }
            };
            let windows = doc.windows();
            scene.windows = windows.len();
            for (window, units) in windows.iter().enumerate() {
                let scene = &mut report.scenes[index];
                if group * windows.len() + window < scene.screened {
                    continue;
                }
                eprintln!(
                    "{}  screening {}/{}  window {}/{}",
                    scene.path,
                    group + 1,
                    report.groups.len(),
                    window + 1,
                    windows.len()
                );
                let flags = worker.request(screen, report, |w| w.screen(&checks, units))?;
                let scene = &mut report.scenes[index];
                for (id, sentence) in flags {
                    scene.targets.entry(id).or_default().insert(sentence);
                    scene.candidates.entry(id).or_default().insert(group);
                }
                scene.screened += 1;
                report.save()?;
            }
            report.scenes[index].groups_done += 1;
        }
        report.save()?;
    }
    if screen.model != verify.model || screen.gpu_layers != verify.gpu_layers {
        worker.server = None;
    }
    for index in 0..report.scenes.len() {
        let scene = &mut report.scenes[index];
        if scene.error.is_some() {
            continue;
        }
        let doc = match scene.read(project) {
            Ok(doc) => doc,
            Err(error) => {
                scene.invalidate(error);
                continue;
            }
        };
        let ids = scene.candidates.keys().copied().collect::<Vec<_>>();
        for id in ids {
            let scene = &mut report.scenes[index];
            if scene.verified.contains(&id) {
                continue;
            }
            eprintln!("{}  verifying paragraph {}", scene.path, id + 1);
            let targets = scene.targets[&id].clone();
            let hints = report.vocabulary.hints(&doc.paragraphs[id].text);
            let verdict = worker.request(verify, report, |w| {
                w.verify(&doc, id, &targets, pass, &hints)
            })?;
            let scene = &mut report.scenes[index];
            match verdict {
                inference::Verdict::Reviewed { quote, retry } => {
                    scene.retries += usize::from(retry);
                    if let Some(quote) = quote {
                        scene.record(&doc, id, quote);
                    }
                    scene.verified.insert(id);
                    scene.unresolved.remove(&id);
                }
                inference::Verdict::Unresolved => {
                    scene.unresolved.insert(id);
                }
            }
            report.save()?;
        }
    }
    Ok(())
}

fn execute(path: &Path, opts: &Options) -> Result<Status> {
    let started = std::time::Instant::now();
    let groups = match opts.pass.as_deref() {
        Some(id) => {
            catalogue::instruction(id)?;
            vec![vec![id]]
        }
        None => catalogue::GROUPS.iter().map(|g| g.to_vec()).collect(),
    };
    let project = Project::load(path).map_err(|e| e.message)?;
    let book = project
        .root
        .anchor()
        .canonicalize()
        .map_err(|e| e.to_string())?;
    let (screen, verify, seconds) = workers(opts, &book)?;
    external(&report::root()?, &book)?;
    let files = source::select(&project, opts)?;
    let mut scenes = vec![];
    for file in files {
        let mut scene = Scene::new(file, &project);
        if opts.overnight {
            overnight::plan(&mut scene, &project);
        }
        eprintln!(
            "{}  {}",
            scene.path,
            scene.error.as_deref().unwrap_or(if scene.registered {
                "registered"
            } else {
                "unregistered"
            })
        );
        scenes.push(scene);
    }
    let mut report = Report::new(
        scenes,
        groups,
        &screen,
        &verify,
        &project,
        opts.resume.as_deref(),
        opts.overnight.then(|| overnight::Night::new(opts, seconds)),
    )?;
    report.save()?;
    eprintln!("Run {}  {}", report.run_id, report.file.display());
    let result = if opts.overnight {
        overnight::run(&project, &mut report, &screen, &verify, started)
    } else {
        sweep(&project, &mut report, &screen, &verify)
    };
    for scene in &mut report.scenes {
        if scene.error.is_none() {
            if let Err(error) = scene.read(&project) {
                scene.invalidate(error)
            }
        }
    }
    report.error = result.err();
    if opts.overnight {
        overnight::summarize(&mut report);
    }
    let interrupted = opts.overnight && overnight::cancelled();
    let complete = report.error.is_none()
        && report.scenes.iter().all(|s| {
            s.error.is_none()
                && s.groups_done == report.groups.len()
                && s.verified.len() == s.candidates.len()
        });
    let failed = report.error.is_some()
        && report.error.as_deref() != Some("Overnight time budget exhausted")
        && report.scenes.iter().all(|s| s.screened == 0);
    report.status = if interrupted {
        "interrupted"
    } else if complete {
        "complete"
    } else if failed {
        "failed"
    } else {
        "partial"
    };
    report.save()?;
    report.print(opts.json);
    Ok(if interrupted {
        Status::Interrupted
    } else if complete {
        Status::Success
    } else if failed {
        Status::Validation
    } else {
        Status::Export
    })
}

pub fn run(path: &Path, opts: &Options) -> Status {
    if opts.capabilities {
        println!(
            "{}",
            serde_json::json!({"version":1,"groups":catalogue::GROUPS,"report_version":1,"resume":true,"overnight":true})
        );
        return Status::Success;
    }
    let result = if let Some(run) = &opts.reverify {
        super::reverify::run(path, opts, run)
    } else {
        match &opts.status {
            Some(id) => report::status(id, opts.json),
            None => execute(path, opts),
        }
    };
    result.unwrap_or_else(|error| {
        eprintln!("proofread: {error}");
        Status::Arguments
    })
}
