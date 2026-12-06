package openMapleClient;

import android.content.Context;
import android.content.SharedPreferences;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import java.util.Locale;

/**
 * 登录页的本机账号与“保存账号密码”存储。
 *
 * 注意：这里保存明文密码只是为了演示原生登录/注册界面。正式环境应由服务器校验账号，
 * 并使用系统 keystore / token 等安全存储，而不是把密码写进 SharedPreferences。
 */
public final class AccountStore {

    private static final String PREF_NAME = "maple_native_login";
    private static final String KEY_ACCOUNTS = "accounts";
    private static final String KEY_REMEMBER = "remember";
    private static final String KEY_SAVED_ACCOUNT = "saved_account";
    private static final String KEY_SAVED_PASSWORD = "saved_password";

    private static AccountStore instance;

    private final SharedPreferences preferences;

    private AccountStore(Context context) {
        preferences = context.getApplicationContext()
                .getSharedPreferences(PREF_NAME, Context.MODE_PRIVATE);
    }

    public static synchronized AccountStore getInstance(Context context) {
        if (instance == null) {
            instance = new AccountStore(context);
        }
        return instance;
    }

    /**
     * 注册或更新本机快捷账号。同名账号直接覆盖旧记录，不再因为本机缓存拒绝注册。
     * 服务端 accounts 表由服务器在首次登录时自动创建，才是账号是否存在的最终来源。
     */
    public boolean register(String account, String password) {
        String normalized = normalize(account);
        if (normalized.isEmpty()) {
            return false;
        }

        JSONArray accounts = readAccounts();
        try {
            boolean updated = false;

            for (int i = 0; i < accounts.length(); i++) {
                JSONObject item = accounts.optJSONObject(i);
                if (item != null && normalized.equals(normalize(item.optString("account", "")))) {
                    item.put("password", password);
                    updated = true;
                    break;
                }
            }

            if (!updated) {
                JSONObject item = new JSONObject();
                item.put("account", account);
                item.put("password", password);
                accounts.put(item);
            }

            preferences.edit()
                    .putString(KEY_ACCOUNTS, accounts.toString())
                    .apply();
            return true;
        } catch (JSONException exception) {
            return false;
        }
    }

    public void saveCredentials(String account, String password) {
        preferences.edit()
                .putBoolean(KEY_REMEMBER, true)
                .putString(KEY_SAVED_ACCOUNT, account)
                .putString(KEY_SAVED_PASSWORD, password)
                .apply();
    }

    public void clearSavedCredentials() {
        preferences.edit()
                .putBoolean(KEY_REMEMBER, false)
                .remove(KEY_SAVED_ACCOUNT)
                .remove(KEY_SAVED_PASSWORD)
                .apply();
    }

    public boolean isRememberChecked() {
        return preferences.getBoolean(KEY_REMEMBER, false);
    }

    public String getSavedAccount() {
        return preferences.getString(KEY_SAVED_ACCOUNT, "");
    }

    public String getSavedPassword() {
        return preferences.getString(KEY_SAVED_PASSWORD, "");
    }

    private JSONArray readAccounts() {
        String raw = preferences.getString(KEY_ACCOUNTS, "[]");
        try {
            return new JSONArray(raw);
        } catch (JSONException exception) {
            return new JSONArray();
        }
    }

    private static String normalize(String value) {
        return value == null ? "" : value.trim().toLowerCase(Locale.ROOT);
    }
}
