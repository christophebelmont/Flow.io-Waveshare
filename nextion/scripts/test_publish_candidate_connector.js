// Run with node; no network or real repository writes.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const vm = require("node:vm");
const path = require("node:path");
const context = vm.createContext({});
vm.runInContext(fs.readFileSync(path.join(__dirname,"publish_candidate_connector.js"),"utf8"),context);
const publish = context.publishCandidateConnector;
async function test() {
    let head = "base", uploaded=0, commits=0, checkpoint="{}", pending="",
        failTree=true;
    const plan = {transfer:{upload_blobs:{blob:["nextion/native.HMI"]},
        tree_changes:{"nextion/native.HMI":"blob"}}};
    const args={root:"/repo",python:"python",stage:"/stage",destination:"/pkg",
        branch:"dev",repository:"owner/name"};
    const tools={
        async exec_command({cmd}) {
            let output;
            if(cmd.includes("verify-package")) output=JSON.stringify({base:"base",tree:"old",expected_tree:"new",plan:"/plan",sha256:"proof"});
            else if(cmd.includes("git remote get-url")) output="https://github.com/owner/name.git";
            else if(cmd.includes("cat '/plan'")) output=JSON.stringify(plan);
            else if(cmd.includes("ls-remote")) output=head+"\trefs/heads/dev";
            else if(cmd.includes("if test -f")) output=checkpoint;
            else if(cmd.includes("hash-object")) output="blob";
            else if(cmd.includes("wc -c")) output="3";
            else if(cmd.includes("base64 -w0")) output="YWJj";
            else if(cmd.includes("printf '%s'")) {
                pending=cmd.match(/printf '%s' '([^']*)'/)[1];
                checkpoint=pending; output="";
            } else if(cmd.includes("confirm-publication")) output=JSON.stringify({published_commit:head});
            else throw Error(cmd);
            return {exit_code:0,output};
        },
        async mcp__codex_apps__github_create_blob({content}) {
            assert.equal(content,"YWJj"); uploaded++; return {structuredContent:{sha:"blob"}};
        },
        async mcp__codex_apps__github_create_tree() {return {structuredContent:{sha:failTree?"wrong":"new"}};},
        async mcp__codex_apps__github_create_commit() {commits++;return {structuredContent:{sha:"commit"}};},
        async mcp__codex_apps__github_update_ref({expected_sha,sha,force}) {
            assert.equal(expected_sha,head); assert.equal(force,false);head=sha;return {structuredContent:{success:true}};
        }
    };
    await assert.rejects(publish(tools,args),/Arbre distant différent/);
    assert.equal(head,"base");assert.equal(commits,0);assert.equal(uploaded,1);
    failTree=false;
    assert.equal((await publish(tools,args)).published_commit,"commit");
    assert.equal(uploaded,1);assert.equal(commits,1);
}
test().then(()=>console.log("PASS: connector exact tree, retry and lease")).catch(e=>{console.error(e);process.exitCode=1;});
