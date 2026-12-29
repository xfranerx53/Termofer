// Test icin Firebase Auth taklidi (sahte-firebase.js'e baglanir)
const S = window.__SAHTE, auth = { currentUser: null }; const din = [];
const hata = m => Object.assign(new Error(m), { code: { EMAIL_EXISTS: "auth/email-already-in-use", INVALID_LOGIN_CREDENTIALS: "auth/invalid-credential", OPERATION_NOT_ALLOWED: "auth/operation-not-allowed" }[m] || "auth/x" });
const post = async (y, b) => { const j = await (await fetch(S + "/v1/" + y, { method: "POST", body: JSON.stringify(b) })).json(); if (j.error) throw hata(j.error.message); return j; };
const koy = u => { auth.currentUser = u; window.__jeton = u?.jeton; try { u ? localStorage.setItem("sahte", JSON.stringify(u)) : localStorage.removeItem("sahte"); } catch {} din.forEach(f => f(u)); };
export const getAuth = () => auth, setPersistence = async () => {}, browserLocalPersistence = 1, browserSessionPersistence = 2;
export const onAuthStateChanged = (a, f) => { din.push(f); setTimeout(() => { try { const u = JSON.parse(localStorage.getItem("sahte")); auth.currentUser = u; window.__jeton = u?.jeton; f(u); } catch { f(null); } }, 20); };
const giris = async (y, e, p) => { if (p.length < 6) throw Object.assign(new Error(), { code: "auth/weak-password" }); const j = await post(y, { email: e, password: p }); const u = { uid: j.localId, email: e, jeton: j.idToken }; koy(u); return { user: u }; };
export const signInWithEmailAndPassword = (a, e, p) => giris("accounts:signInWithPassword", e, p), createUserWithEmailAndPassword = (a, e, p) => giris("accounts:signUp", e, p);
export const sendPasswordResetEmail = async (a, e) => { window.__posta = e; }, sendEmailVerification = async () => {}, signOut = async () => koy(null);
export const EmailAuthProvider = { credential: (e, p) => ({ e, p }) }, reauthenticateWithCredential = (u, k) => post("accounts:signInWithPassword", { email: k.e, password: k.p });
export const deleteUser = async u => { await post("accounts:delete", { idToken: u.jeton }); koy(null); };
