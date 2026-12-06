// Reusable adapter for an authenticated GitHub tool host.
// Call with the tool object and paths. Only summaries leave the tool host.
async function publishCandidateConnector(tools, {root, python, stage, destination, branch, repository}) {
    const quote = value => "'" + String(value).replace(/'/g, "'\\''") + "'";
    async function shell(command, max_output_tokens = 10000) {
        let r = await tools.exec_command({cmd: "cd " + quote(root) + " && " + command, max_output_tokens});
        while (r.session_id) {
            const next = await tools.write_stdin({session_id:r.session_id, chars:"", yield_time_ms:1000, max_output_tokens});
            r = {...next, output:r.output + next.output};
        }
        if (r.exit_code !== 0) throw Error(r.output.slice(-1800));
        return r.output.trim();
    }
    const cli = quote(python) + " nextion/scripts/hmi_reference.py ";
    const args = " --stage " + quote(stage) + " --destination " + quote(destination) + " --branch " + quote(branch);
    const verified = JSON.parse(await shell(cli + "verify-package" + args));
    const remote = await shell("git remote get-url --push origin");
    if (!["https://github.com/"+repository, "https://github.com/"+repository+".git",
          "git@github.com:"+repository+".git"].includes(remote))
        throw Error("Dépôt distant différent");
    const plan = JSON.parse(await shell("cat " + quote(verified.plan), 200000));
    const ref = "refs/heads/" + branch;
    const head = () => shell("git ls-remote --exit-code origin " + quote(ref));
    const checkpoint = verified.plan + ".connector-progress.json";
    let progress = JSON.parse(await shell("if test -f "+quote(checkpoint)+"; then cat "+quote(checkpoint)+"; else echo '{}'; fi"));
    if (progress.plan !== verified.sha256 || progress.repository !== repository || progress.branch !== branch)
        progress = {plan:verified.sha256, repository, branch, uploaded:[]};
    async function save() {
        await shell("printf '%s' " + quote(JSON.stringify(progress)) + " > " + quote(checkpoint+".tmp") +
            " && mv " + quote(checkpoint+".tmp") + " " + quote(checkpoint));
    }
    async function api(method, properties) {
        const r = await tools["mcp__codex_apps__github_" + method]({repository_full_name:repository,...properties});
        if (r.isError || !r.structuredContent) throw Error(method + ": " + JSON.stringify(r.structuredContent || r.content).slice(0,1200));
        return r.structuredContent;
    }
    const confirm = commit => shell(cli + "confirm-publication" + args + " --commit " + quote(commit));
    if (progress.commit && (await head()).split(/\s+/)[0] === progress.commit)
        return JSON.parse(await confirm(progress.commit));
    if ((await head()).split(/\s+/)[0] !== verified.base)
        throw Error("Base distante modifiée");
    for (const [sha, names] of Object.entries(plan.transfer.upload_blobs)) {
        if (progress.uploaded.includes(sha)) continue;
        const path = destination + "/" + names[0];
        if (await shell("git hash-object " + quote(path)) !== sha) throw Error("Blob modifié : "+names[0]);
        const size = Number(await shell("wc -c < " + quote(path)));
        let content = "";
        for (let offset=0; offset<size; offset+=600000) {
            content += await shell("dd if="+quote(path)+" bs=600000 skip="+(offset/600000)+" count=1 status=none | base64 -w0", 1000000);
        }
        if (content.length !== Math.ceil(size/3)*4) throw Error("Base64 incomplet : "+names[0]);
        const result = await api("create_blob",{content,encoding:"base64"});
        if (result.sha !== sha) throw Error("SHA GitHub différent : "+names[0]);
        progress.uploaded.push(sha);
        await save();
    }
    // Reverify content and base after transfers. Only the exact plan is committed.
    const fresh = JSON.parse(await shell(cli+"verify-package"+args));
    if (fresh.sha256 !== verified.sha256 || (await head()).split(/\s+/)[0] !== verified.base)
        throw Error("Colis ou base modifiés");
    const tree = await api("create_tree",{base_tree_sha:verified.tree,tree_elements:Object.entries(plan.transfer.tree_changes)
        .map(([path,sha])=>({path,sha,mode:"100644",type:"blob"}))});
    if (tree.sha !== verified.expected_tree) throw Error("Arbre distant différent de l’arbre vérifié");
    const commit = await api("create_commit",{parent_sha:verified.base,tree_sha:tree.sha,
        message:"build(nextion): publish approved native HMI candidate [skip ci]"});
    progress.commit=commit.sha;
    await save();
    const update = await api("update_ref",{branch_name:branch,sha:commit.sha,expected_sha:verified.base,force:false});
    if (!update.success) throw Error("Mise à jour GitHub refusée");
    return JSON.parse(await confirm(commit.sha));
}
